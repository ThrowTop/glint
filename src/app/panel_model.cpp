#include "app/panel_model.h"

#include "BuildInfo.h"
#include "app/update.h"

#include "app/keys.h"
#include "core/log.h"
#include "lua/config_file.h"
#include "platform/windows_actions.h"
#include "platform/windows_desktop.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"
#include "platform/windows_winrt.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <ranges>
#include <thread>
#include <utility>

using namespace aui;

namespace launcher {
namespace {

std::optional<NSWindow> window() { return NSApplication::window("launcher"); }

NSScreen screenFor(DisplaySetting setting) {
    switch (setting) {
    case DisplaySetting::pointer: return NSScreen::withMouse();
    case DisplaySetting::activeWindow: return NSScreen::main();
    case DisplaySetting::main: break;
    }
    return NSScreen::screens()[0];
}

NSImage imageOf(const std::shared_ptr<const IconPixels>& pixels) {
    return NSImage(
        pixels->data(), IconStore::size, IconStore::size, 2,
        [](void* kept) { delete static_cast<std::shared_ptr<const IconPixels>*>(kept); },
        new std::shared_ptr<const IconPixels>(pixels));
}

constexpr float pageTurn = 0.28f;

void beepUnless(bool worked) {
    if (!worked)
        MessageBeep(MB_ICONWARNING);
}

} // namespace

PanelModel::PanelModel()
    : session_(launcherFolders(),
          {.post = [](std::function<void()> function) { DispatchQueue::main.async(std::move(function)); },
              .changed = [this] { changed(); },
              .settings = [this](std::string extension) { openSettings(std::move(extension)); },
              .restart = [this] { restart(); },
              .update = [this] { installUpdate(); },
              .lookForUpdate = [this] { lookForUpdate(Asked::inSearch); },
              .openWith =
                  [this](std::string text) {
                      if (!shown_)
                          show();
                      openWith(std::move(text));
                  },
              .filesChosen =
                  [this](std::vector<std::string> files) {
                      if (!shown_)
                          show();
                      session_.showFiles(std::move(files));
                      follow(0);
                  },
              .aside = [this](bool away) { stepAside(away); },
              .opened =
                  [this](bool worked) {
                      if (!worked)
                          MessageBeep(MB_ICONWARNING);
                      // The next opening begins with what was used last, laid out before.
                      else if (!shown_ && !session_.depth() && session_.query().empty()) {
                          session_.setQuery("");
                          follow(0);
                      }
                  },
              .pills =
                  [this] {
                      if (shown_)
                          withAnimation(motion(0.25f), [this] { redraw(); });
                  },
              .listensToClipboard = !GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0)}),
      size_(windowSize()),
      shortcut_([this, alive = std::weak_ptr(alive_)](Shortcut::Request what) {
          DispatchQueue::main.async(guard(alive, [this, what] { request(what); }));
      }) {
    session_.setQuery("");
}

void PanelModel::start(bool quietly) {
    started_ = true;
    // It has one place; tools that drag any window leave it there.
    if (const auto panel = window())
        panel->setMovable(false);
    useShortcut();
    // The first time there is nothing to find yet.
    if (!session_.itemCount())
        session_.refresh();
    wasRefreshing_ = session_.refreshing();
    installed_ = isInstalled();
    if (installed_)
        std::thread([this, alive = std::weak_ptr(alive_), folder = session_.folders().cache / L"update"] {
            const UpdateState state = readUpdate(folder, GLINT_VERSION_TEXT);
            if (state.updated)
                notify("Glint was updated", "This is version " GLINT_VERSION_TEXT ". Click to see what's new.", pageOf(GLINT_VERSION_TEXT));
            if (!state.ready.empty())
                DispatchQueue::main.async(guard(alive, [this, state] { takeUpdate(state.ready); }));
        }).detach();
    // Without its shortcut nothing else would tell.
    if (!shortcutProblem_.empty() && !quietly)
        show();
}

void PanelModel::useShortcut() {
    if (!listening_)
        return;
    hotkeys_ = session_.globalKeys();
    std::vector<std::string> names{session_.config().hotkey};
    for (const Session::Key& hotkey : hotkeys_)
        names.push_back(hotkey.shortcut);
    if (names == registered_ && shortcutProblem_.empty())
        return;
    registered_ = names;
    std::vector<Hotkey> hotkeys;
    for (const std::string& name : names)
        hotkeys.push_back(parseHotkey(name).value_or(Hotkey()));
    shortcutProblem_.clear();
    const std::vector<bool> works = shortcut_.set(hotkeys);
    if (const auto taken = std::ranges::find(works, false); taken != works.end())
        shortcutProblem_ = std::format(
            "The shortcut {} is taken by another program.", shownShortcut(names[static_cast<size_t>(taken - works.begin())]));
}

void PanelModel::listen(bool on) {
    listening_ = on;
    if (on)
        useShortcut();
    else {
        shortcut_.set({});
        registered_.clear();
    }
    redraw();
}

void PanelModel::restart() {
    if (startAgain())
        NSApplication::terminate();
    else
        MessageBeep(MB_ICONWARNING);
}

void PanelModel::takeUpdate(const std::string& version) {
    session_.setUpdate(version);
    // Rows on the screen stay as they are.
    if (!shown_ && !session_.depth() && session_.query().empty()) {
        session_.setQuery("");
        follow(0);
    }
    redraw();
}

void PanelModel::lookForUpdate(Asked asked) {
    const auto now = std::chrono::system_clock::now();
    if (asked == Asked::inSearch) {
        if (!installed_)
            notify("Glint " GLINT_VERSION_TEXT, "Only a copy that was installed gets updates.");
        else if (!updateReady().empty())
            notify(std::format("Glint {} is ready", updateReady()), "\"Restart to Update\" is in the panel. Click to see what's new.",
                pageOf(updateReady()));
    }
    if (!installed_ || updating.get() || (asked == Asked::inSearch && !updateReady().empty()) || (asked == Asked::no && (!session_.config().updates || now < nextUpdate_)))
        return;
    // Also when it fails, as without a connection.
    nextUpdate_ = now + std::chrono::hours(1);
    if (asked != Asked::no) {
        updating = true;
        updateSaid = "Looking for a newer version…";
    }
    std::thread([this, alive = std::weak_ptr(alive_), folder = session_.folders().cache / L"update", asked, now] {
        if (asked == Asked::no) {
            const auto next = std::chrono::system_clock::from_time_t(lastUpdateCheck(folder)) + std::chrono::days(1);
            // A clock that was wrong does not put it off for longer.
            if (next > now && next <= now + std::chrono::days(1)) {
                DispatchQueue::main.async(guard(alive, [this, next] { nextUpdate_ = next; }));
                return;
            }
        }
        const UpdateResult result = getUpdate(folder, GLINT_VERSION_TEXT);
        DispatchQueue::main.async(guard(alive, [this, result, asked] {
            if (result.problem.empty())
                nextUpdate_ = std::chrono::system_clock::now() + std::chrono::days(1);
            if (asked != Asked::no) {
                updating = false;
                updateSaid = !result.problem.empty() ? result.problem : result.version.empty() ? "This is the newest version." : "";
            }
            if (!result.version.empty())
                takeUpdate(result.version);
            if (asked != Asked::inSearch)
                return;
            if (!result.version.empty())
                lookForUpdate(asked); // says that it is ready
            else
                notify("Glint " GLINT_VERSION_TEXT, updateSaid.get());
        }));
    }).detach();
}

void PanelModel::showWhatsNew() {
    openItem(pageOf(updateReady().empty() ? GLINT_VERSION_TEXT : updateReady()), OpenMode::normal, {});
}

void PanelModel::installUpdate() {
    if (launcher::installUpdate(session_.folders().cache / L"update")) {
        NSApplication::terminate();
        return;
    }
    takeUpdate("");
    updateSaid = "The update could not be started. The log says why.";
    notify("Glint was not updated", "The settings can look for the update again.");
}

void PanelModel::watchLog(bool on) {
    if (!on)
        return log::onWrite({});
    // Many lines can come at once.
    log::onWrite([this, alive = std::weak_ptr(alive_), waits = std::make_shared<std::atomic<bool>>(false)] {
        if (!waits->exchange(true))
            DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.2, guard(alive, [this, waits] {
                *waits = false;
                logged = logged.get() + 1;
            }));
    });
    logged = logged.get() + 1;
}

void PanelModel::openSettings(std::string extension) {
    hide();
    extensions_ = session_.extensions();
    askedExtension = std::move(extension);
    if (std::string file = wallpaperFile(); file != wallpaperFile_) {
        wallpaperFile_ = std::move(file);
        wallpaper_ = {};
    }
    redraw();
    if (const auto settings = NSApplication::window("settings"))
        settings->makeKeyAndOrderFront();
}

void PanelModel::choose(const std::string& name, std::optional<std::string> value) {
    session_.choose(name, std::move(value));
    extensions_ = session_.extensions();
    useShortcut();
    redraw();
}

void PanelModel::chooseSoon(const std::string& name, std::optional<std::string> value) {
    session_.choose(name, std::move(value), false);
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.4, whileAlive([this, number = ++chosenSoon_] {
        if (number == chosenSoon_)
            session_.saveChosen();
    }));
    redraw();
}

void PanelModel::rebind(
    const std::string& place, const std::string& before, const std::string& now, const std::string& use) {
    if (before == now)
        return;
    const bool everywhere = place == "hotkey:";
    const auto usual = [&](const std::string& shortcut) {
        return everywhere ? session_.usualGlobalUse(shortcut) : session_.usualUse(shortcut);
    };
    // One of a row's actions leaves its usual key by itself when it gets another one.
    const bool ofRow = std::ranges::any_of(
        usualActionKeys, [&](const UsualKey& key) { return key.use == use && key.shortcut == before; });
    if (!before.empty()) {
        if (usual(before) == use || (ofRow && now.empty()))
            session_.choose(place + before, "");
        else
            session_.choose(place + before, std::nullopt);
    }
    const bool back = std::ranges::any_of(
        usualActionKeys, [&](const UsualKey& key) { return key.use == use && key.shortcut == now; });
    if (!now.empty())
        session_.choose(place + now, usual(now) == use || back ? std::nullopt : std::optional(use));
    useShortcut();
    redraw();
}

void PanelModel::useUsualKeys() {
    const Choices choices = session_.choices();
    for (const auto& [name, value] : choices) {
        if (name.starts_with("key:") || name.starts_with("hotkey:"))
            session_.choose(name, std::nullopt);
    }
    useShortcut();
    redraw();
}

std::string PanelModel::keyOf(std::string_view use) const {
    const std::vector<Session::Key> keys = session_.panelKeys();
    const auto found = std::ranges::find(keys, use, &Session::Key::use);
    return found == keys.end() ? "" : shownShortcut(found->shortcut);
}

std::string PanelModel::importFlow() {
    const std::string result = session_.importFlow();
    redraw();
    return result;
}

std::optional<std::string> PanelModel::useData(const std::filesystem::path& folder) {
    if (auto problem = setDataFolder(session_.folders(), folder))
        return problem;
    session_.useData(folder);
    extensions_ = session_.extensions();
    useShortcut();
    redraw();
    return std::nullopt;
}

void PanelModel::exportData(std::function<void(std::string)> done) {
    const std::chrono::zoned_time now(
        std::chrono::current_zone(), std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
    NSSavePanel panel;
    panel.title = "Export";
    panel.nameFieldStringValue = std::format("Glint {:%Y-%m-%d}.zip", now);
    const bool open = panel.begin([this, done](NSApplication::ModalResponse response, const URL& url) {
        if (response != NSApplication::ModalResponse::OK)
            return;
        std::filesystem::path file = toWide(url.path());
        if (_wcsicmp(file.extension().c_str(), L".zip") != 0)
            file += L".zip";
        std::thread([alive = std::weak_ptr(alive_), folders = session_.folders(), file, done] {
            const auto problem = launcher::exportData(folders, file);
            DispatchQueue::main.async(guard(alive, [problem, file, done]() mutable {
                done(problem ? *problem : "Exported to " + toUtf8(file.make_preferred().wstring()));
            }));
        }).detach();
    });
    if (!open)
        done("Windows' dialog could not be opened.");
}

void PanelModel::turnExtension(size_t index, bool on) {
    if (index < extensions_.size())
        choose("extension:" + extensions_[index].name, on ? std::nullopt : std::optional<std::string>("false"));
}

namespace {

std::string optionName(const ExtensionOption& option) { return "option:" + option.extension + ":" + option.name; }
std::string wordName(const std::string& extension, const std::string& was) { return "word:" + extension + ":" + was; }

std::string trimmed(std::string_view text) {
    const size_t start = std::min(text.find_first_not_of(" \t"), text.size());
    return std::string(text.substr(start, text.find_last_not_of(" \t") + 1 - start));
}

} // namespace

OptionValue PanelModel::optionValue(size_t extension, size_t option) const {
    if (extension >= extensions_.size() || option >= extensions_[extension].options.size())
        return {};
    const ExtensionOption& wanted = extensions_[extension].options[option];
    const auto draft = drafts_.find(optionName(wanted));
    return draft == drafts_.end() ? wanted.value : draft->second;
}

std::string PanelModel::optionText(size_t extension, size_t option) const {
    const OptionValue value = optionValue(extension, option);
    if (const auto text = std::get_if<std::string>(&value))
        return *text;
    if (const auto number = std::get_if<double>(&value))
        return std::format("{}", *number);
    std::string all;
    if (const auto list = std::get_if<std::vector<std::string>>(&value)) {
        for (const std::string& each : *list)
            all += (all.empty() ? "" : "; ") + each;
    }
    return all;
}

void PanelModel::setOption(size_t extension, size_t option, OptionValue value) {
    if (extension < extensions_.size() && option < extensions_[extension].options.size() &&
        value != optionValue(extension, option))
        setDraft(optionName(extensions_[extension].options[option]), std::move(value));
}

std::string PanelModel::keyword(size_t extension, size_t word) const {
    if (extension >= extensions_.size() || word >= extensions_[extension].keywords.size())
        return "";
    const Session::Keyword& wanted = extensions_[extension].keywords[word];
    const auto draft = drafts_.find(wordName(extensions_[extension].name, wanted.was));
    return draft == drafts_.end() ? wanted.now : std::get<std::string>(draft->second);
}

void PanelModel::setKeyword(size_t extension, size_t word, std::string now) {
    if (extension >= extensions_.size() || word >= extensions_[extension].keywords.size())
        return;
    // It is one word, in small letters.
    std::erase(now, ' ');
    for (char& c : now)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    if (now != keyword(extension, word))
        setDraft(wordName(extensions_[extension].name, extensions_[extension].keywords[word].was), std::move(now));
}

void PanelModel::setDraft(const std::string& name, OptionValue value) {
    drafts_[name] = std::move(value);
    newDrafts_.insert(name);
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.7, whileAlive([this, number = ++draftNumber_] {
        if (number == draftNumber_)
            takeDrafts();
    }));
    redraw();
}

void PanelModel::takeDrafts() {
    const size_t loads = session_.commandLoads();
    for (const std::string& name : std::exchange(newDrafts_, {})) {
        const OptionValue value = drafts_[name];
        for (const Session::ExtensionInfo& extension : extensions_) {
            for (const Session::Keyword& word : extension.keywords) {
                if (wordName(extension.name, word.was) == name)
                    session_.nameKeyword(extension.name, word.was, std::get<std::string>(value));
            }
            for (const ExtensionOption& option : extension.options) {
                if (optionName(option) != name)
                    continue;
                OptionValue chosen = value;
                const auto text = std::get_if<std::string>(&value);
                if (text && option.kind == ExtensionOption::Kind::list) {
                    std::vector<std::string> list;
                    for (const auto part : std::views::split(*text, ';')) {
                        if (std::string each = trimmed(std::string_view(part)); !each.empty())
                            list.push_back(std::move(each));
                    }
                    chosen = list.empty() ? OptionValue() : OptionValue(std::move(list));
                } else if (text && trimmed(*text).empty() && option.kind != ExtensionOption::Kind::choice) {
                    chosen = {};
                }
                session_.choose(name, chosen == OptionValue() || chosen == option.usual ? std::nullopt
                                                                                       : std::optional(jsonOf(chosen)));
            }
        }
    }
    // Otherwise they stay until the extensions are there again.
    if (loads == session_.commandLoads() && !session_.loadsExtensions())
        drafts_.clear();
    useShortcut();
    redraw();
}

std::optional<std::string> PanelModel::modifyExtension(const std::string& name) {
    auto problem = session_.modify(name);
    extensions_ = session_.extensions();
    redraw();
    return problem;
}

std::optional<std::string> PanelModel::revertExtension(const std::string& name) {
    auto problem = session_.revert(name);
    extensions_ = session_.extensions();
    redraw();
    return problem;
}

void PanelModel::request(Shortcut::Request what) {
    // Another program can ask before the application runs.
    if (!started_)
        return DispatchQueue::main.async(whileAlive([this, what = std::move(what)] { request(what); }));
    if (what.task == Task::run) {
        asked_.push_back(std::move(what));
        return runAsked();
    }
    if (what.task == Task::pick)
        return pick(what);
    const std::string use = !what.task && what.shortcut && what.shortcut <= hotkeys_.size() ? hotkeys_[what.shortcut - 1].use : "";
    if (use.starts_with("run ")) {
        run(use.substr(4), beepUnless);
        return;
    }
    const std::string wanted = what.task ? what.text : use.starts_with("query ") ? use.substr(6) : "";
    // The shortcut that opened it closes it again, but one that is open without the focus gets that instead.
    const bool front = shown_ && NSApplication::keyWindow() == window();
    if (what.task == Task::toggle ? toggleCloses(front, session_.renamed(wanted), session_.query(), session_.depth())
                                  : !what.task && front && opened_ == what.shortcut)
        return hide();
    opened_ = what.shortcut;
    if (!wanted.empty())
        leftQuery_.clear(); // instead of it
    show();
    if (!wanted.empty())
        openWith(wanted);
}

void PanelModel::run(const std::string& title, std::function<void(bool)> done) {
    // A list of another program stays, and what is typed there is only for it.
    if (!shown_ || picking())
        return session_.run(title, {}, std::move(done));
    std::string typed = session_.typed();
    hide();
    session_.run(title, std::move(typed), std::move(done));
}

void PanelModel::runAsked() {
    if (!session_.ready())
        return;
    for (const Shortcut::Request& each : std::exchange(asked_, {})) {
        const auto answer = [once = std::make_shared<std::function<void(Answer, size_t)>>(each.answer)](Answer what) {
            if (const auto tell = std::exchange(*once, {}))
                tell(what, 0);
        };
        if (!session_.knows(each.text)) {
            answer(Answer::unknown);
            continue;
        }
        run(each.text, [answer](bool worked) { answer(worked ? Answer::done : Answer::failed); });
        // Windows can ask the owner something first, and nobody should wait for that.
        DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.1, [answer] { answer(Answer::done); });
    }
}

void PanelModel::pick(Shortcut::Request& what) {
    if (shown_)
        leave();
    recalled_ = 0;
    opened_ = 0;
    const size_t select = session_.pick(std::move(what.pick), [this, answer = std::move(what.answer)](std::optional<size_t> place) {
        asker_.reset();
        answer(place ? Answer::done : Answer::cancelled, place.value_or(0));
    });
    // Nobody waits for the choice any more.
    asker_ = std::make_unique<ProcessEnd>(what.process, [this, alive = std::weak_ptr(alive_), number = ++picks_] {
        DispatchQueue::main.async(guard(alive, [this, number] {
            if (picking() && number == picks_)
                hide();
        }));
    });
    follow(select);
    show();
}

void PanelModel::openWith(std::string text) {
    session_.reset();
    recalled_ = 0;
    session_.setQuery(session_.renamed(std::move(text)));
    // Also puts the cursor behind it.
    follow(0);
}

void PanelModel::show() {
    const auto panel = window();
    if (!panel)
        return;
    const bool opens = !shown_;
    if (opens) {
        aside_ = false;
        cameFrom_ = GetForegroundWindow();
        const NSScreen screen = screenFor(session_.config().display);
        const CGRect area = screen.visibleFrame();
        const CGSize size = windowSize();
        // All of it stays on the screen: the pills above the panel, and below as many rows as there can be.
        constexpr float gap = 8;
        const float whole = size.height - 2 * Look::margin - Look::taskRoom;
        const float wanted = area.size.height * static_cast<float>(session_.config().position) / 100;
        const float top = std::max(std::min(wanted, area.size.height - whole - gap), Look::taskRoom + gap);
        panel->setFrameTopLeftPoint({std::round(area.origin.x + (area.size.width - size.width) / 2),
                                        std::round(area.origin.y + top) - Look::margin - Look::taskRoom},
            screen);
    }
    shown_ = true;
    if (opens)
        session_.dropOldPills();
    if (const int seconds = session_.config().remember; opens && seconds && !picking() && !leftQuery_.empty() && query.get().empty() &&
                                                        std::chrono::steady_clock::now() - leftAt_ < std::chrono::seconds(seconds)) {
        selectsFrom = 0;
        openWith(leftQuery_);
    }
    POINT pointer{};
    GetCursorPos(&pointer);
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    // Whoever asks can have no right to the front to pass on, and the right that came with the shortcut is gone with the next
    // input elsewhere, before the first picture.
    earnForeground();
    asked = asked.get() + 1;
    panel->makeKeyAndOrderFront();
    withAnimation(motion(0.25f), [this] { settled = true; });
    // After the first picture is on its way.
    DispatchQueue::main.async(whileAlive([this] {
        if (!shown_)
            return;
        if (!shortcutProblem_.empty()) {
            useShortcut();
            redraw();
        }
        // A list of another program needs nothing of it.
        if (picking())
            return;
        session_.refresh();
        wasRefreshing_ = true;
        lookForUpdate(Asked::no);
    }));
}

// What was typed can be recalled.
void PanelModel::leave() {
    if (picking())
        return;
    leftQuery_ = session_.pages().front().query;
    leftAt_ = std::chrono::steady_clock::now();
    recalled_ = 0;
    if (leftQuery_.empty())
        return;
    std::erase(queries_, leftQuery_);
    queries_.push_back(leftQuery_);
    if (queries_.size() > 50)
        queries_.erase(queries_.begin());
}

bool PanelModel::recall() {
    if (picking())
        return false;
    const size_t next = recalled_ + 1;
    // Only from an empty field or from one that was recalled, so nothing typed is lost.
    if (session_.depth() || selected.get() || next > queries_.size() ||
        query.get() != (recalled_ ? queries_[queries_.size() - recalled_] : ""))
        return false;
    openWith(queries_[queries_.size() - next]);
    recalled_ = next;
    return true;
}

void PanelModel::hide() {
    if (!shown_)
        return;
    leave();
    shown_ = false;
    opened_ = 0;
    if (const auto panel = window())
        panel->orderOut();
    putAway();
}

void PanelModel::stepAside(bool away) {
    const HWND before = static_cast<HWND>(cameFrom_);
    if (away) {
        DWORD process = 0;
        GetWindowThreadProcessId(before, &process);
        if (!shown_ || !process || process == GetCurrentProcessId())
            return;
        aside_ = true;
        SetForegroundWindow(before);
        return;
    }
    if (!std::exchange(aside_, false) || !shown_)
        return;
    earnForeground();
    asked = asked.get() + 1;
    if (const auto panel = window())
        panel->makeKeyAndOrderFront();
    // Without the keys it would stay there for good.
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.3, whileAlive([this] {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        if (shown_ && !aside_ && process != GetCurrentProcessId())
            hide();
    }));
}

// Now, so the next opening finds it ready.
void PanelModel::putAway() {
    settled = false;
    pictures_.closed();
    rowFiles_.closed();
    // Also ends the wait for one that is still being read.
    ++previews_;
    preview_ = {};
    // The key counts until then, so the next opening is as the settings say.
    previewing_ = std::nullopt;
    pill_ = std::pair(uint64_t(0), false);
    session_.close();
    follow(0);
}

void PanelModel::changed() {
    if (const CGSize size = windowSize(); size.width != size_.width || size.height != size_.height) {
        size_ = size;
        if (const auto panel = window())
            panel->setContentSize(size);
    }
    const bool finished = wasRefreshing_ && !session_.refreshing();
    wasRefreshing_ = session_.refreshing();
    // With them come the shortcuts that they ask for.
    const bool loaded = std::exchange(commandLoads_, session_.commandLoads()) != session_.commandLoads();
    if (loaded || finished)
        useShortcut();
    runAsked();
    if (const auto settings = NSApplication::window("settings"); loaded && settings && settings->isVisible()) {
        std::erase_if(drafts_, [&](const auto& draft) { return !newDrafts_.contains(draft.first); });
        extensions_ = session_.extensions();
        redraw();
    }
    if (finished) {
        // Rows on the screen stay as they are, unless there were none to begin with.
        if (!shown_ || (session_.rows().empty() && !session_.depth()))
            session_.setQuery(query.get());
    }
    if (query.get() != session_.query()) {
        query = session_.query();
        written = written.get() + 1;
    }
    // Where the extension wants to begin, unless the owner has moved already.
    if (const auto wish = session_.takeWish(); wish && !selected.get()) {
        pointed_ = false;
        selected = *wish;
    }
    if (const size_t rows = session_.rows().size(); selected.get() >= rows)
        selected = rows ? rows - 1 : 0;
    if (!session_.waitingForExtensions())
        busy = false;
    watchHeld();
    // Not while it is hidden: nothing of it is drawn then.
    if (shown_)
        redraw();
}

const std::vector<Session::Page>& PanelModel::pages() const {
    (void)revision_.get();
    return session_.pages();
}

std::optional<ColorScheme> PanelModel::appearance() const {
    switch (session_.config().appearance) {
    case AppearanceSetting::light: return ColorScheme::Light;
    case AppearanceSetting::dark: return ColorScheme::Dark;
    case AppearanceSetting::automatic: break;
    }
    return std::nullopt;
}

std::string PanelModel::notice() const {
    (void)revision_.get();
    if (const size_t marks = session_.marks().size(); marking())
        return std::format("{} marked. Enter shows what can be done with {}.", marks, marks == 1 ? "it" : "them");
    if (const Pick* const pick = session_.picking()) {
        const size_t shown = session_.rows().size(), all = pick->list.items.size();
        return query.get().empty() && shown < all ? std::format("{} of {} are shown. Type to find the others.", shown, all) : "";
    }
    if (!query.get().empty() || session_.depth())
        return "";
    if (!shortcutProblem_.empty())
        return shortcutProblem_;
    if (!session_.itemCount())
        return session_.refreshing() ? "Looking for your programs…" : "No programs were found.";
    const std::vector<std::string> problems = session_.problems();
    return problems.empty() ? "" : problems.front();
}

std::string PanelModel::info() const {
    const Session::Page& page = session_.pages().back();
    return page.kind == Session::Page::Kind::actions ? page.origin->extension.info : "";
}

NSImage PanelModel::icon(const Row& row) {
    if (!row.iconFile.empty())
        return pictures_.find(Pictures::Source::image, row.iconFile, IconStore::size);
    if (!row.iconOf.empty())
        return pictures_.find(Pictures::Source::icon, row.iconOf, IconStore::size);
    const IconStore::Icon* stored = session_.icons().find(row.iconKey);
    if (!stored || !stored->pixels)
        return {};
    CachedIcon& cached = storeIcons_[row.iconKey];
    if (cached.pixels != stored->pixels) {
        cached.pixels = stored->pixels;
        cached.image = imageOf(cached.pixels);
    }
    return cached.image;
}

NSImage PanelModel::tile(const Row& row) {
    if (row.iconFile.empty())
        return icon(row);
    return pictures_.find(Pictures::Source::image, row.iconFile, 360);
}

NSImage PanelModel::pictureInRow(const std::string& file, int size) {
    (void)revision_.get();
    return pictures_.find(Pictures::Source::seen, file, size);
}

const RowFiles::Seen& PanelModel::filesInRow(const std::vector<std::string>& paths) {
    (void)revision_.get();
    return rowFiles_.find(paths);
}

bool PanelModel::showsContent(const Session::Page& page) {
    return std::ranges::any_of(page.rows, [](const Row& row) { return !row.extension.content.empty(); });
}

void PanelModel::measuredRow(uint64_t page, const Band& row, bool selected) {
    // What is known stays when the panel closes: the layout tells only what is different. Pages that are gone do not come back.
    if (!measured_.contains(page))
        std::erase_if(measured_, [&](const auto& each) { return !std::ranges::contains(session_.pages(), each.first, &Session::Page::id); });
    Measured& known = measured_[page];
    if (known.rows.size() <= row.row)
        known.rows.resize(row.row + 1);
    known.rows[row.row] = row.height;
    if (selected && known.band != row) {
        known.band = row;
        measures_ = measures_.get() + 1;
    }
}

void PanelModel::measuredList(uint64_t page, float height) {
    if (std::exchange(measured_[page].height, height) != height)
        measures_ = measures_.get() + 1;
}

PanelModel::Band PanelModel::band(uint64_t page) const {
    (void)measures_.get();
    const auto known = measured_.find(page);
    return known == measured_.end() ? Band() : known->second.band;
}

std::optional<float> PanelModel::contentHeight(uint64_t page) const {
    (void)measures_.get();
    const auto known = measured_.find(page);
    return known == measured_.end() ? std::nullopt : known->second.height;
}

int PanelModel::pageStep(bool down) const {
    const Session::Page& page = session_.pages().back();
    const int usual = static_cast<int>(visibleRows());
    const auto known = measured_.find(page.id);
    if (!showsContent(page) || known == measured_.end())
        return usual;
    const Look look = this->look();
    const float room = look.listHeight(visibleRows()) - Look::padding;
    float used = 0;
    int step = 0;
    // As many as fit from the selected one on, so that one of them stays in sight.
    for (size_t row = selected.get(); row < page.rows.size(); down ? ++row : --row) {
        const float height = row < known->second.rows.size() && known->second.rows[row] > 0 ? known->second.rows[row] : look.rowHeight;
        used += height + Look::rowSpacing;
        if (used > room)
            break;
        ++step;
    }
    return std::max(step - 1, 1);
}

NSImage PanelModel::wallpaper() {
    if (!wallpaper_ && !wallpaperFile_.empty())
        wallpaper_ = pictures_.find(Pictures::Source::lasting, wallpaperFile_, 1280);
    return wallpaper_;
}

const Row* PanelModel::previewed() const {
    const Session::Page& page = session_.pages().back();
    if (page.kind == Session::Page::Kind::actions)
        return &*page.origin;
    return selected.get() < page.rows.size() ? &page.rows[selected.get()] : nullptr;
}

// For the whole list, so that the width stays while the selection moves.
bool PanelModel::opensPreview() const {
    const Config& config = session_.config();
    if (config.preview == PreviewSetting::always)
        return true;
    // The actions of a row leave it as it was.
    const std::vector<Session::Page>& pages = session_.pages();
    const Session::Page& page = pages.size() > 1 && pages.back().kind == Session::Page::Kind::actions ? pages[pages.size() - 2] : pages.back();
    // Tiles need the width.
    if (Session::columnsOf(page))
        return false;
    // Not for what comes in below the programs.
    const bool automatic = config.preview == PreviewSetting::automatic && page.own.empty();
    return std::ranges::any_of(page.rows, [&](const Row& row) {
        const ExtensionRow& given = row.extension;
        if (given.preview == ExtensionPreview())
            return false;
        const bool file = !given.file.empty() && given.preview.file == given.file;
        return given.opensPreview.value_or(automatic && (given.preview.open || (file ? config.previewFiles : config.previewText)));
    });
}

const Shown* PanelModel::preview() {
    const Row* const row = previewed();
    if (!row)
        return nullptr;
    if (!previewing_.get().value_or(opensPreview()))
        return nullptr;

    const ExtensionPreview& given = row->extension.preview;
    const std::string file = !given.file.empty() ? given.file : given.text.empty() ? row->item.path : "";
    std::string key = std::format("{}\n{}\n{}\n{}", row->title, row->subtitle, file, given.text);
    for (const auto& [name, value] : given.facts)
        key += std::format("\n{}\t{}", name, value);
    if (key == preview_.key) {
        if (preview_.icon && !preview_.image)
            preview_.image = icon(*row);
        return &preview_;
    }
    preview_ = {.key = key,
        .title = row->title,
        .subtitle = row->subtitle,
        .image = icon(*row),
        .symbol = row->symbol,
        .color = row->color,
        .text = given.text,
        .code = given.code,
        .lua = given.lua,
        .facts = given.facts,
        .given = !given.facts.empty()};
    // Also ends the wait for the row before.
    const int number = ++previews_;
    if (file.empty())
        return &preview_;
    // As many lines as a file nearly always gets, so that nothing moves when they come.
    if (!preview_.given)
        preview_.facts = {{"Kind", " "}, {" ", " "}, {"Changed", " "}};
    // Moving through the rows quickly reads only the last one's file.
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.05, whileAlive([this, file, number] {
        if (number != previews_ || !shown_)
            return;
        std::thread([this, alive = std::weak_ptr(alive_), file, number] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            FilePreview read = previewFile(file, 760);
            if (SUCCEEDED(com))
                CoUninitialize();
            DispatchQueue::main.async(guard(alive, [this, number, file, read = std::move(read)] {
                if (number != previews_)
                    return;
                if (read.picture) {
                    preview_.image = NSImage(
                        read.picture->pixels.data(), read.picture->width, read.picture->height, 2,
                        [](void* kept) { delete static_cast<std::shared_ptr<const Picture>*>(kept); },
                        new std::shared_ptr<const Picture>(read.picture));
                    preview_.icon = read.icon;
                }
                if (preview_.given) {
                    redraw();
                    return;
                }
                if (!read.text.empty()) {
                    preview_.text = read.text;
                    preview_.code = true;
                    preview_.lua = file.ends_with(".lua");
                }
                preview_.facts = read.facts;
                redraw();
            }));
        }).detach();
    }));
    return &preview_;
}

void PanelModel::togglePreview() {
    withAnimation(motion(pageTurn), [&] { previewing_ = preview() == nullptr; });
}

void PanelModel::follow(size_t select) {
    const size_t rows = session_.rows().size();
    pointed_ = false;
    selected = rows ? std::min(select, rows - 1) : 0;
    if (query.get() != session_.query()) {
        query = session_.query();
        written = written.get() + 1;
    }
    watchBusy();
    watchHeld();
    redraw();
}

// Files are there after about 0.2 s. When they take longer, such as at the first search, what waits for them is shown.
void PanelModel::watchHeld() {
    const uint64_t held = session_.held();
    if (!held || held == held_)
        return;
    held_ = held;
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.5, whileAlive([this, held] {
        if (held != session_.held())
            return;
        session_.showHeld();
        changed();
    }));
}

void PanelModel::watchBusy() {
    if (!session_.waitingForExtensions() || !shown_ || busy.get())
        return;
    // Most answer at once, and something that only flashes would disturb.
    DispatchQueue::main.asyncAfter(DispatchTime::now() + 0.25, whileAlive([this, wait = ++waits_] {
        if (wait == waits_ && shown_ && session_.waitingForExtensions())
            busy = true;
    }));
}

void PanelModel::setQuery(std::string text) {
    query = text;
    recalled_ = 0;
    session_.setQuery(std::move(text));
    follow(0);
}

void PanelModel::move(int by) {
    pointed_ = false;
    POINT pointer{};
    GetCursorPos(&pointer);
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    const size_t rows = session_.rows().size();
    if (!rows)
        return;
    const auto last = static_cast<ptrdiff_t>(rows) - 1;
    const auto now = static_cast<ptrdiff_t>(selected.get());
    // Past an end is the other end, but only for a single step.
    if (by == 1 && now == last)
        selected = 0;
    else if (by == -1 && now == 0)
        selected = rows - 1;
    else
        selected = static_cast<size_t>(std::clamp<ptrdiff_t>(now + by, 0, last));
}

void PanelModel::moveLines(int by) {
    const auto columns = static_cast<ptrdiff_t>(session_.columns());
    if (!columns)
        return move(by);
    const auto last = static_cast<ptrdiff_t>(session_.rows().size()) - 1;
    const auto now = static_cast<ptrdiff_t>(selected.get());
    // Into the last line even where it has no tile below.
    if (now + by * columns > last && now / columns < last / columns)
        move(static_cast<int>(last - now));
    else if (now + by * columns >= 0 && now + by * columns <= last)
        move(by * static_cast<int>(columns));
}

void PanelModel::point(size_t index) {
    POINT pointer{};
    GetCursorPos(&pointer);
    if (pointer.x == pointerX_ && pointer.y == pointerY_)
        return;
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    if (index < session_.rows().size()) {
        selected = index;
        pointed_ = true;
    }
}

bool PanelModel::mark() {
    if (!session_.mark(selected.get())) {
        MessageBeep(MB_ICONWARNING);
        return false;
    }
    if (selected.get() + 1 < session_.rows().size())
        move(1);
    redraw();
    return true;
}

void PanelModel::activate(size_t row, size_t action) {
    // With files marked Enter is about them.
    if (marking() && !action) {
        withAnimation(motion(pageTurn), [&] {
            session_.showMarked(row);
            follow(0);
        });
        return;
    }
    open(row, action);
}

void PanelModel::click(size_t row, EventModifiers modifiers) {
    const auto second = modifiers.contains(EventModifiers::Control) ? session_.actionWith(row, "ctrl+enter")
                        : modifiers.contains(EventModifiers::Shift) ? session_.actionWith(row, "shift+enter")
                                                                    : std::nullopt;
    activate(row, second.value_or(0));
}

void PanelModel::open(size_t row, size_t action) {
    if (row >= session_.rows().size() || action >= session_.rows()[row].actions.size())
        return;
    if (session_.staysOpen(row, action)) {
        const bool again = session_.rows()[row].actions[action].again;
        const size_t depth = session_.depth();
        const std::string before = session_.query();
        withAnimation(motion(pageTurn), [&] {
            session_.act(row, action);
            const bool same = session_.depth() == depth && session_.query() == before;
            follow(same ? std::min(row, session_.rows().size() - !session_.rows().empty()) : 0);
        });
        // What is typed next is about the next one.
        if (again) {
            const std::string& all = query.get();
            selectsFrom = session_.depth() ? 0 : all.size() - std::min(session_.typed().size(), all.size());
            written = written.get() + 1;
        }
        return;
    }
    leave();
    if (!picking())
        leftQuery_.clear(); // it is done with
    // Out of sight first. It goes from the screen when this thread is done, so nothing may wait here.
    shown_ = false;
    opened_ = 0;
    if (const auto panel = window())
        panel->orderOut();
    if (!session_.act(row, action))
        MessageBeep(MB_ICONWARNING);
    putAway();
}

bool PanelModel::doesAgain(const std::string& shortcut) const {
    const std::optional<size_t> action = session_.actionWith(selected.get(), shortcut);
    return action && session_.rows()[selected.get()].actions[*action].again;
}

bool PanelModel::press(const std::string& shortcut) {
    // Keys are about the rows of what is typed now.
    if (session_.held()) {
        session_.showHeld();
        changed();
    }
    const auto& own = session_.config().keys;
    if (const auto found = own.find(shortcut); found != own.end())
        return !found->second.empty() && command(found->second);
    if (const std::optional<size_t> action = session_.actionWith(selected.get(), shortcut)) {
        activate(selected.get(), *action);
        return true;
    }
    if (shortcut == "shift+tab" && offerNext(-1))
        return true;
    const std::string usual = session_.usualUse(shortcut);
    return !usual.empty() && command(usual);
}

bool PanelModel::command(const std::string& name) {
    // Another program waits for a choice, and what is typed is no search.
    if (picking() && (name == "tasks" || name == "settings" || name == "recall" || name == "mark" || name == "refresh" ||
                         name.starts_with("query ") || name.starts_with("run ") || name.starts_with("action ")))
        return false;
    if (name == "choose")
        activate(selected.get());
    else if (name == "down")
        moveLines(1);
    else if (name == "up") {
        if (selected.get() || !recall())
            moveLines(-1);
    } else if (name == "page down")
        move(pageStep(true));
    else if (name == "page up")
        move(-pageStep(false));
    else if (name == "actions")
        return showActions();
    else if (name == "back")
        return back();
    else if (name == "leave") {
        if (const uint64_t open = openPill())
            togglePill(open);
        else if (!back())
            hide();
    } else if (name == "close")
        hide();
    else if (name == "complete")
        complete();
    else if (name == "preview")
        togglePreview();
    else if (name == "refresh") {
        session_.setQuery(std::string(session_.query()));
        redraw();
    } else if (name == "tasks")
        return showTasks();
    else if (name == "settings")
        openSettings();
    else if (name == "recall")
        recall();
    else if (name == "mark")
        mark();
    else if (name.starts_with("open "))
        activate(static_cast<size_t>(name.back() - '1'));
    else if (name.starts_with("query "))
        openWith(name.substr(6));
    else if (name.starts_with("run ")) {
        run(name.substr(4), beepUnless);
    } else if (name.starts_with("action ")) {
        const std::optional<size_t> action = session_.actionNamed(selected.get(), std::string_view(name).substr(7));
        if (!action)
            return false;
        activate(selected.get(), *action);
    } else
        return false;
    return true;
}

bool PanelModel::showActions() {
    bool shown = false;
    withAnimation(motion(pageTurn), [&] {
        shown = session_.showActions(selected.get());
        if (shown)
            follow(0);
    });
    return shown;
}

std::vector<const Activity*> PanelModel::pills() const {
    (void)revision_.get();
    std::vector<const Activity*> all;
    for (const Activity& activity : session_.activities()) {
        if (activity.state == Activity::State::running || !activity.seen)
            all.push_back(&activity);
    }
    return all;
}

uint64_t PanelModel::openPill() const {
    const auto [id, open] = pill_.get();
    const std::vector<const Activity*> all = pills();
    if (open && std::ranges::contains(all, id, &Activity::id))
        return id;
    const auto asks = std::ranges::find_if(all, [&](const Activity* each) { return each->opens && each->id != id; });
    return asks == all.end() ? 0 : (*asks)->id;
}

void PanelModel::togglePill(uint64_t activity) {
    withAnimation(motion(0.35f), [&] { pill_ = std::pair(activity, openPill() != activity); });
}

void PanelModel::dropPill(uint64_t activity) {
    const auto known = std::ranges::find(session_.activities(), activity, &Activity::id);
    if (known == session_.activities().end())
        return;
    if (known->state == Activity::State::running)
        return session_.stopTask(activity);
    withAnimation(motion(0.25f), [&] {
        session_.removeTask(activity);
        redraw();
    });
}

void PanelModel::openFileOf(uint64_t activity, bool inFolder) {
    const auto known = std::ranges::find(session_.activities(), activity, &Activity::id);
    if (known == session_.activities().end())
        return;
    const std::string file = known->file;
    hide();
    if (inFolder)
        showInFolder(file, beepUnless);
    else
        openItem(file, OpenMode::normal, beepUnless);
}

void PanelModel::copyOf(uint64_t activity) {
    const auto known = std::ranges::find(session_.activities(), activity, &Activity::id);
    if (known == session_.activities().end())
        return;
    copyText(!known->copy.empty() ? known->copy : known->details.empty() ? known->text : known->details);
    hide();
}

std::vector<std::pair<size_t, const ExtensionRow*>> PanelModel::extensionPills() const {
    (void)revision_.get();
    std::vector<std::pair<size_t, const ExtensionRow*>> all;
    if (!picking()) {
        for (const auto& [number, pill] : session_.pills())
            all.emplace_back(number, &pill);
    }
    return all;
}

NSImage PanelModel::pillPicture(size_t number, const ExtensionRow& pill) {
    if (pill.icon.empty() && pill.iconOf.empty()) {
        pillPictures_.erase(number);
        return {};
    }
    // The one before stays until this one is read, so there is always the same view, which moves with the others.
    if (const NSImage read = pill.icon.empty() ? pictures_.find(Pictures::Source::icon, pill.iconOf, IconStore::size)
                                               : pictures_.find(Pictures::Source::image, pill.icon, IconStore::size))
        pillPictures_[number] = read;
    return pillPictures_[number];
}

void PanelModel::pressPill(size_t number, size_t action) {
    const auto known = session_.pills().find(number);
    if (known == session_.pills().end() || action >= known->second.actions.size())
        return;
    const ExtensionRow pill = known->second;
    const ExtensionAction& what = pill.actions[action];
    if (!what.query.empty())
        return openWith(what.query);
    const bool stays = !what.symbol.empty() || what.keepsOpen;
    if (!stays)
        hide();
    session_.press(pill, action, stays);
}

bool PanelModel::showTasks() {
    bool shown = false;
    withAnimation(motion(pageTurn), [&] {
        shown = session_.showTasks();
        if (shown)
            follow(0);
    });
    return shown;
}

void PanelModel::offer(size_t choice) {
    session_.offer(choice);
    follow(0);
}

bool PanelModel::offerNext(int by) {
    const ExtensionRow* const now = offers();
    if (!now)
        return false;
    const size_t count = now->choices.size();
    offer((now->chosen + count + static_cast<size_t>(by + static_cast<int>(count))) % count);
    return true;
}

void PanelModel::complete() {
    if (offerNext(1))
        return;
    const size_t row = selected.get();
    if (row < session_.rows().size() && !session_.rows()[row].actions.empty() &&
        session_.rows()[row].actions.front().kind == ActionKind::command)
        open(row, 0);
    else
        showActions();
}

bool PanelModel::back() {
    if (!session_.depth())
        return false;
    withAnimation(motion(pageTurn), [&] { follow(session_.back().value_or(0)); });
    return true;
}

} // namespace launcher
