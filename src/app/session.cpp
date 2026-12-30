#include "app/session_parts.h"
#include "app/update.h"

#include "core/calculator.h"
#include "core/log.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "platform/windows_actions.h"
#include "platform/windows_icons.h"
#include "platform/windows_index.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <ctime>
#include <tuple>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <ranges>
#include <system_error>
#include <utility>

namespace launcher {
namespace {

int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

Session::Session(Folders folders, Callbacks callbacks)
    : folders_(std::move(folders)), callbacks_(std::move(callbacks)), self_(std::make_shared<Session*>(this)),
      clipboard_(folders_.clipboard.empty() ? nullptr : std::make_shared<ClipboardHistory>(folders_.clipboard)) {
    readData();
    icons_ = loadIcons(folders_.cache / L"icons.bin");
    loadConfiguration();
    setItems(loadIndex(folders_.cache / L"index.tsv").value_or(std::vector<Item>()));
    startExtensions();
}

void Session::useData(std::filesystem::path folder) {
    saveChosen();
    // It reads the folder's name.
    if (refresher_.joinable())
        refresher_.join();
    folders_.data = std::move(folder);
    history_ = {};
    pins_ = {};
    choices_.clear();
    unreadable_.clear();
    fileProblems_.clear();
    readData();
    loadConfiguration();
    setItems(std::move(indexed_));
    startExtensions();
    callbacks_.changed();
}

void Session::readData() {
    std::error_code error;
    // A chosen folder can be on a drive that is not there now. Then nothing is saved, instead of beginning anew.
    std::filesystem::create_directories(folders_.data, error);
    dataAvailable_ = std::filesystem::is_directory(folders_.data, error);
    if (!dataAvailable_)
        fileProblems_.push_back("The data folder is not available; nothing will be remembered.");

    const auto read = [&](const char* name, auto load, auto& into) {
        const std::filesystem::path file = folders_.data / name;
        if (auto loaded = load(file)) {
            into = std::move(*loaded);
        } else if (std::filesystem::exists(file, error)) {
            // Another program can hold it for a moment; then it is not damaged.
            if (!readFile(file)) {
                unreadable_.insert(name);
                fileProblems_.push_back(std::format("{} could not be opened; changes to it are not kept.", name));
                return;
            }
            // Kept, because the next save would write over it.
            std::filesystem::path aside = file;
            aside += ".damaged";
            for (int i = 2; std::filesystem::exists(aside, error); ++i)
                aside = std::format(L"{}.damaged{}", file.wstring(), i);
            std::filesystem::rename(file, aside, error);
            fileProblems_.push_back(std::format(
                "{} could not be read and is kept as {}.", file.filename().string(), aside.filename().string()));
        }
    };
    read("history.tsv", loadHistory, history_);
    read("pins.tsv", loadPins, pins_);
    bool whole = false;
    read("settings.lua", [&](const std::filesystem::path& file) { return loadChoices(file, &whole); }, choices_);
    // The first time, and when this version has settings that the file does not show yet.
    if (!whole && mayWrite("settings.lua"))
        saveChoices(folders_.data / L"settings.lua", choices_);
    for (const std::string& problem : fileProblems_)
        log::write(log::Level::warning, "data", problem);
    if (dataAvailable_ && !std::filesystem::exists(folders_.data / L"config.lua", error) && !error)
        replaceFile(folders_.data / L"config.lua", newConfigFile());
    if (dataAvailable_)
        writeEditorFile(folders_.data / L".luarc.json", folders_.extensions / L"glint.d.lua");
}

Session::~Session() {
    saveChosen();
    // The threads end first, because they read self_. What they have posted finds it gone.
    stopping_ = true;
    if (refresher_.joinable())
        refresher_.join();
    extensions_.reset();
    self_.reset();
}

void Session::post(std::function<void()> function) {
    callbacks_.post([weak = std::weak_ptr(self_), function = std::move(function)] {
        if (weak.lock())
            function();
    });
}

std::vector<std::string> Session::problems() const {
    std::vector<std::string> all = fileProblems_;
    for (const std::string& problem : config_.problems)
        all.push_back("config.lua: " + problem);
    for (const std::string& problem : aliasProblems_)
        all.push_back(problem);
    all.append_range(extensionProblems_);
    return all;
}

std::vector<std::filesystem::path> Session::extensionFolders() const {
    return {folders_.extensions, folders_.data / L"extensions"};
}

void Session::startExtensionsSoon() {
    startsLater_ = std::ranges::contains(activities_, Activity::State::running, &Activity::state);
    if (!startsLater_)
        startExtensions();
}

void Session::startExtensions() {
    startsLater_ = false;
    extensionProblems_.clear();
    pills_.clear();
    extensions_.reset();
    // Their pages and rows go with them, and what they were doing.
    pages_.resize(1);
    top().given.clear();
    top().rows.clear();
    std::erase_if(activities_, [](const Activity& activity) { return activity.state == Activity::State::running; });
    const bool again = host_++ != 0;
    // The commands stay until the new ones are there, so the list does not change twice.
    loadingCommands_ = true;
    if (again)
        setItems(std::move(indexed_));
    const auto post = [this, host = host_](std::function<void()> function) {
        this->post([this, host, function = std::move(function)] {
            if (host == host_)
                function();
        });
    };
    extensions_ = std::make_unique<ExtensionHost>(extensionFolders(), folders_.data / L"storage", config_.extensions,
        ExtensionHost::Callbacks{
            .commands =
                [this, post, again](std::vector<ExtensionCommand> commands) {
                    post([this, again, commands = std::move(commands)]() mutable {
                        commands_ = std::move(commands);
                        ++commandLoads_;
                        tellSettings();
                        loadingCommands_ = false;
                        if (const std::string item = std::exchange(chosenMeanwhile_, {}); !item.empty())
                            runCommand(item);
                        setItems(std::move(indexed_));
                        // Until now the search did not know them, nor that the query calls one.
                        const std::string keyword = splitCommand(query()).first;
                        const bool calls = !keyword.empty() && std::ranges::contains(commands_, keyword, &ExtensionCommand::keyword);
                        if ((again || calls) && !query().empty() && top().kind == Page::Kind::search) {
                            top().own.clear();
                            fillSearch(top());
                            if (calls)
                                top().held = false;
                            arrange(top());
                        }
                        callbacks_.changed();
                    });
                },
            .options =
                [this, post](std::vector<ExtensionOption> options) {
                    post([this, options = std::move(options)]() mutable { options_ = std::move(options); });
                },
            .rows =
                [this, post](uint64_t query, size_t handler, std::vector<ExtensionRow> rows) {
                    post([this, query, handler, rows = std::move(rows)]() mutable {
                        takeRows(query, handler, std::move(rows));
                    });
                },
            .answered = [this, post](uint64_t query) { post([this, query] { takeAnswered(query); }); },
            .acted =
                [this, post] {
                    post([this] {
                        ask(top());
                        callbacks_.changed();
                    });
                },
            .aside =
                [this, post](bool away) {
                    post([this, away] {
                        if (callbacks_.aside)
                            callbacks_.aside(away);
                    });
                },
            .activity =
                [this, post](Activity activity) {
                    // Each host counts from one.
                    post([this, activity = std::move(activity)]() mutable {
                        activity.id += host_ << 32;
                        takeActivity(std::move(activity));
                    });
                },
            .pill =
                [this, post](size_t number, std::optional<ExtensionRow> pill) {
                    post([this, number, pill = std::move(pill)]() mutable { takePill(number, std::move(pill)); });
                },
            .settings =
                [this, post] {
                    post([this] {
                        if (callbacks_.settings)
                            callbacks_.settings({});
                    });
                },
            .restart =
                [this, post] {
                    post([this] {
                        if (callbacks_.restart)
                            callbacks_.restart();
                    });
                },
            .lookForUpdate =
                [this, post] {
                    post([this] {
                        if (callbacks_.lookForUpdate)
                            callbacks_.lookForUpdate();
                    });
                },
            .openWith =
                [this, post](std::string text) {
                    post([this, text = std::move(text)]() mutable {
                        if (callbacks_.openWith)
                            callbacks_.openWith(std::move(text));
                    });
                },
            .filesChosen =
                [this, post](std::vector<std::string> files) {
                    post([this, files = std::move(files)]() mutable {
                        if (callbacks_.filesChosen)
                            callbacks_.filesChosen(std::move(files));
                    });
                },
            .start =
                [this, post](std::string title) {
                    post([this, title = std::move(title)] {
                        run(title, {}, [this, title](bool worked) {
                            if (worked)
                                return;
                            extensionProblems_.push_back(std::format("There is nothing called \"{}\" to start.", title));
                            log::write(log::Level::warning, "glint", extensionProblems_.back());
                            callbacks_.changed();
                        });
                    });
                },
            .choose =
                [this, post](std::string name, std::optional<std::string> value) {
                    post([this, name = std::move(name), value = std::move(value)]() mutable {
                        choose(name, std::move(value));
                    });
                },
            .edit =
                [this, post](std::vector<std::string> paths, int line, std::string editor) {
                    post([this, paths = std::move(paths), line, editor = std::move(editor)] {
                        openInEditor(editor.empty() ? config_.editor : editor, paths, line);
                    });
                },
            .recordClipboard =
                [this, post](std::optional<ClipLimits> limits) {
                    post([this, limits] {
                        if (!clipboard_ || !callbacks_.listensToClipboard)
                            return;
                        if (limits)
                            clipboard_->limit(*limits);
                        if (!limits)
                            recorder_.reset();
                        else if (!recorder_)
                            recorder_ = std::make_unique<ClipboardRecorder>(clipboard_);
                    });
                },
            .report =
                [this, post](std::string text) {
                    post([this, text = std::move(text)] {
                        // An extension can fail with every letter typed.
                        if (extensionProblems_.size() == 50)
                            extensionProblems_.erase(extensionProblems_.begin());
                        extensionProblems_.push_back(text);
                        callbacks_.changed();
                    });
                },
        },
        settingsOf(config_), folders_.cache / L"files", clipboard_);
    tellSettings();
    ask(top());
    if (open_)
        extensions_->opened();
}

void Session::setItems(std::vector<Item> items) {
    indexed_ = std::move(items);
    std::vector<Item> named = indexed_;
    joinOlderPages(named);
    // Before the first index nothing has a name yet.
    aliasProblems_ = applyAliases(named, config_.aliases);
    if (indexed_.empty())
        aliasProblems_.clear();
    for (const ExtensionCommand& command : commands_) {
        Item& item = named.emplace_back(
            Item{.id = idOf(command), .title = command.title, .keywords = command.words, .kind = ItemKind::command});
        if (!command.keyword.empty())
            item.aliases = {command.keyword};
    }
    search_ = Search(std::move(named));
}

void Session::setQuery(std::string query) {
    Page& page = top();
    const std::string before = std::exchange(page.query, std::move(query));
    if (page.kind == Page::Kind::search) {
        folded_ = fold(page.query).letters;
        // The rows of the same command stay until it has given others.
        const std::string keyword = splitCommand(page.query).first;
        if (keyword.empty() || keyword != splitCommand(before).first)
            page.given.clear();
        // Those of a command are not what a search begins with.
        if (std::ranges::contains(commands_, splitCommand(before).first, &ExtensionCommand::keyword) &&
            keyword != splitCommand(before).first)
            page.rows.clear();
    }
    ask(page);
}

// The page's rows for its query, anew.
void Session::ask(Page& page) {
    page.own.clear();
    if (page.kind == Page::Kind::search) {
        fillSearch(page);
    } else if (page.kind == Page::Kind::actions) {
        const std::u32string wanted = fold(page.query).letters;
        for (const RowAction& action : page.origin->actions) {
            if (!wanted.empty() && !matchScore(wanted, fold(action.title)))
                continue;
            Row row;
            row.title = action.title;
            row.symbol = action.symbol;
            row.actions = {action};
            page.own.push_back(std::move(row));
        }
    }
    if (page.kind == Page::Kind::pick) {
        for (const size_t place : pick_->find(page.query))
            page.own.push_back(rowFor(*pick_, place));
    }
    if (page.kind == Page::Kind::tasks) {
        const std::u32string wanted = fold(page.query).letters;
        for (const Activity& activity : activities_) {
            if (wanted.empty() || matchScore(wanted, fold(activity.title)))
                page.own.push_back(rowFor(activity));
        }
    }
    page.old = true;
    page.number = ++number_;
    // Also the actions of extensions, for a file.
    const std::string file = page.kind == Page::Kind::actions ? page.origin->item.path : "";
    const bool all = page.kind == Page::Kind::actions && page.origin->actions.empty();
    page.waiting = (page.kind != Page::Kind::actions && page.kind != Page::Kind::tasks && page.kind != Page::Kind::pick) || !file.empty() || all;
    if (page.kind == Page::Kind::search && page.query.empty() && !open_)
        page.waiting = false;
    page.held = page.waiting && page.kind == Page::Kind::search && page.good < page.own.size() && extensions_->findsFiles();
    page.above.reset();
    arrange(page);
    // Even then what was going on for the page before is given up.
    ExtensionHost::Query asked{.number = page.number,
        .text = page.query,
        .extension = page.extension,
        .function = page.function,
        .file = file,
        .program = page.origin && page.origin->item.kind == ItemKind::application,
        .files = all ? marked_ : std::vector<std::string>(),
        .nothing = !page.waiting};
    if (page.kind == Page::Kind::search && !page.query.empty())
        asked.used = usedFiles();
    tell(std::move(asked));
}

void Session::tell(ExtensionHost::Query asked) {
    const auto keep = [&](const Row& row) {
        if (row.extension.query && !std::ranges::contains(asked.kept, row.extension.query))
            asked.kept.push_back(row.extension.query);
    };
    for (const Page& other : pages_) {
        std::ranges::for_each(other.rows, keep);
        if (other.origin)
            keep(*other.origin);
    }
    extensions_->query(std::move(asked));
}

void Session::fillSearch(Page& page) {
    page.good = 0;
    const std::string keyword = splitCommand(page.query).first;
    if (!keyword.empty() && std::ranges::contains(commands_, keyword, &ExtensionCommand::keyword))
        return;
    // A path is not the name of a program; what lies there comes from an extension.
    if (page.query.size() > 2 && page.query[1] == ':' && (page.query[2] == '\\' || page.query[2] == '/'))
        return;
    if (const auto result = calculate(page.query)) {
        Row row;
        row.title = *result;
        row.subtitle = page.query;
        row.symbol = "equal";
        row.result = *result;
        row.actions.push_back({ActionKind::copyResult, "Copy Result", "doc.on.doc"});
        page.own.push_back(std::move(row));
        page.good = 1;
    }
    const bool updates = page.query.empty() && !update_.empty();
    const size_t taken = page.own.size() + updates;
    const size_t room = static_cast<size_t>(config_.results) - std::min<size_t>(config_.results, taken);
    for (const Result& found : search_.find(page.query, history_, pins_, now(), room)) {
        page.own.push_back(rowFor(*found.item));
        page.good += !found.weak;
    }
    // Last, so that Enter on an empty search does what it always does.
    if (updates) {
        Row row;
        row.title = "Restart to Update";
        row.subtitle = std::format("Glint {} is ready", update_);
        row.symbol = "arrow.clockwise";
        row.actions.push_back({ActionKind::update, "Restart to Update", "arrow.clockwise"});
        row.actions.push_back({ActionKind::whatsNew, "What's New", "sparkles"});
        page.own.push_back(std::move(row));
        page.good = page.own.size();
    }
}

void Session::arrange(Page& page) {
    const auto weak = page.own.begin() + static_cast<ptrdiff_t>(std::min(page.good, page.own.size()));
    // Those of the query before stay for that moment, as the rows of a command do.
    if (page.held && !page.good)
        return;
    page.rows.assign(page.own.begin(), weak);
    const auto rises = [&](size_t handler, const Row& row) {
        return page.above == handler && !row.extension.file.empty() && beginsLike(page.query, row.title);
    };
    if (page.above) {
        for (const Row& row : page.given[*page.above]) {
            if (rises(*page.above, row))
                page.rows.push_back(row);
        }
    }
    if (!page.held)
        page.rows.append_range(std::ranges::subrange(weak, page.own.end()));
    for (const auto& [handler, rows] : page.given) {
        for (const Row& row : rows) {
            if (!rises(handler, row))
                page.rows.push_back(row);
        }
    }
    for (Row& row : page.rows)
        useOwnKeys(row.actions);
}

void Session::showHeld() {
    if (std::exchange(top().held, false))
        arrange(top());
}

void Session::takeRows(uint64_t query, size_t handler, std::vector<ExtensionRow> rows) {
    if (query != top().number)
        return;
    Page& page = top();
    if (std::exchange(page.old, false))
        page.given.clear();
    std::vector<Row>& given = page.given[handler];
    given.clear();
    const std::u32string wanted = page.kind == Page::Kind::actions ? fold(page.query).letters : U"";
    for (ExtensionRow& row : rows) {
        // What the row offers itself is not said twice.
        if (page.kind == Page::Kind::actions &&
            std::ranges::contains(page.origin->actions, row.title, &RowAction::title))
            continue;
        if (wanted.empty() || matchScore(wanted, fold(row.title)))
            given.push_back(rowFor(std::move(row)));
    }
    if (page.held && std::ranges::any_of(given, [&](const Row& row) {
            return !row.extension.file.empty() && beginsLike(page.query, row.title);
        })) {
        page.held = false;
        page.above = handler;
    }
    arrange(page);
    if (const auto first = std::ranges::find_if(page.rows, [](const Row& row) { return row.extension.selected; });
        first != page.rows.end())
        wish_ = first - page.rows.begin();
    callbacks_.changed();
}

void Session::takeAnswered(uint64_t query) {
    if (query != top().number)
        return;
    Page& page = top();
    page.waiting = false;
    if (std::exchange(page.old, false) && !page.given.empty()) {
        page.given.clear();
        arrange(page);
    }
    showHeld();
    callbacks_.changed();
}

void Session::takeActivity(Activity activity) {
    const auto known = std::ranges::find(activities_, activity.id, &Activity::id);
    if (activity.state == Activity::State::gone) {
        if (known != activities_.end())
            activities_.erase(known);
    } else if (known == activities_.end())
        activities_.insert(activities_.begin(), std::move(activity));
    else
        *known = std::move(activity);
    if (startsLater_)
        startExtensionsSoon();
    if (top().kind == Page::Kind::tasks)
        ask(top());
    callbacks_.changed();
}

void Session::takePill(size_t number, std::optional<ExtensionRow> pill) {
    const auto shown = [](const ExtensionRow& row) {
        std::vector<std::pair<std::string, std::string>> actions;
        for (const ExtensionAction& action : row.actions)
            actions.emplace_back(action.title, action.symbol);
        return std::tuple(row.title, row.subtitle, row.icon, row.iconOf, row.symbol, row.accessory, row.progress, actions);
    };
    const auto known = pills_.find(number);
    const bool same = known == pills_.end() ? !pill : pill && shown(known->second) == shown(*pill);
    // Also one that looks the same has new functions.
    if (pill)
        pills_.insert_or_assign(number, std::move(*pill));
    else
        pills_.erase(number);
    if (!same && callbacks_.pills)
        callbacks_.pills();
}

void Session::dropOldPills() {
    const auto now = static_cast<double>(std::time(nullptr));
    std::erase_if(pills_, [&](const auto& pill) { return pill.second.expires > 0 && pill.second.expires <= now; });
}

bool Session::showTasks() {
    if (top().kind == Page::Kind::tasks)
        return true;
    if (activities_.empty())
        return false;
    Row origin;
    origin.title = "What Is Going On";
    origin.symbol = "arrow.triangle.2.circlepath";
    push({.title = origin.title, .origin = std::move(origin), .kind = Page::Kind::tasks});
    return true;
}

void Session::takeWindows(std::vector<OpenWindow> windows) {
    windows_ = std::move(windows);
    // In place: only their actions change.
    for (Row& row : pages_.front().own) {
        if (row.item.kind == ItemKind::application && !row.item.id.empty())
            row = rowFor(Item(row.item));
    }
    arrange(pages_.front());
    callbacks_.changed();
}

void Session::push(Page page) {
    page.id = ++lastPage_;
    pages_.push_back(std::move(page));
    ask(top());
}

bool Session::mark(size_t row) {
    // Not on what lies on top of the page that is about them.
    if (std::ranges::contains(pages_, Page::Kind::actions, &Page::kind) || row >= rows().size())
        return false;
    const std::string& path = rows()[row].item.path;
    if (path.size() < 3 || path[1] != ':')
        return false;
    if (!std::erase(marked_, path))
        marked_.push_back(path);
    return true;
}

void Session::showMarked(size_t row) {
    Row origin;
    origin.title = std::format("{} Files", marked_.size());
    origin.symbol = "checkmark.circle";
    push({.title = "Actions", .origin = std::move(origin), .left = row, .kind = Page::Kind::actions});
}

void Session::showFiles(std::vector<std::string> paths) {
    reset();
    if (paths.size() == 1) {
        ExtensionRow file;
        file.title = paths[0].substr(paths[0].find_last_of('\\') + 1);
        file.file = paths[0];
        push({.title = "Actions", .origin = rowFor(std::move(file)), .kind = Page::Kind::actions});
    } else if (!paths.empty()) {
        marked_ = std::move(paths);
        showMarked(0);
    }
}

bool Session::showActions(size_t row) {
    if (top().kind == Page::Kind::actions || row >= rows().size() ||
        (rows()[row].actions.size() < 2 && !rows()[row].asks))
        return false;
    push({.title = "Actions", .origin = rows()[row], .left = row, .kind = Page::Kind::actions});
    return true;
}

std::optional<size_t> Session::back() {
    if (!depth())
        return std::nullopt;
    const size_t left = top().left;
    pages_.pop_back();
    // What it was still waiting for was given up when the other page was opened.
    if (top().waiting)
        ask(top());
    else
        tell({.number = ++number_, .nothing = true});
    return left;
}

size_t Session::pick(std::shared_ptr<const Pick> list, std::function<void(std::optional<size_t>)> done) {
    reset();
    pick_ = std::move(list);
    picked_ = std::move(done);
    top().kind = Page::Kind::pick;
    top().title = pick_->list.prompt;
    ask(top());
    const auto selected = std::ranges::find(rows(), pick_->list.selected, &Row::place);
    return selected == rows().end() ? 0 : static_cast<size_t>(selected - rows().begin());
}

void Session::endPick(std::optional<size_t> place) {
    if (!std::exchange(pick_, nullptr))
        return;
    Page& page = pages_.front();
    page.kind = Page::Kind::search;
    page.title.clear();
    page.own.clear();
    page.rows.clear();
    std::exchange(picked_, nullptr)(place);
}

void Session::reset() {
    pages_.resize(1);
    endPick(std::nullopt);
    marked_.clear();
    setQuery("");
}

void Session::close() {
    if (std::exchange(open_, false))
        extensions_->happened("close");
    extensions_->closed();
    // What has ended was shown now; the list still has the latest.
    size_t ended = 0;
    std::erase_if(activities_, [&](Activity& activity) {
        if (activity.state == Activity::State::running)
            return false;
        activity.seen = true;
        return ++ended > 20;
    });
    reset();
}

std::optional<size_t> Session::actionWith(size_t row, std::string_view shortcut) const {
    if (row >= rows().size())
        return std::nullopt;
    const std::vector<RowAction>& actions = rows()[row].actions;
    const auto found = std::ranges::find(actions, shortcut, &RowAction::shortcut);
    return found == actions.end() ? std::nullopt : std::optional<size_t>(found - actions.begin());
}

std::optional<size_t> Session::actionNamed(size_t row, std::string_view title) const {
    if (row >= rows().size())
        return std::nullopt;
    const std::vector<RowAction>& actions = rows()[row].actions;
    const auto found =
        std::ranges::find_if(actions, [&](const RowAction& action) { return sameText(plainTitle(action), title); });
    return found == actions.end() ? std::nullopt : std::optional<size_t>(found - actions.begin());
}

bool Session::staysOpen(size_t rowIndex, size_t actionIndex) const {
    if (rowIndex >= rows().size() || actionIndex >= rows()[rowIndex].actions.size())
        return true;
    if (rows()[rowIndex].asks && !actionIndex)
        return true;
    const RowAction& action = rows()[rowIndex].actions[actionIndex];
    if (action.again)
        return true;
    switch (action.kind) {
    case ActionKind::pin:
    case ActionKind::unpin:
    case ActionKind::command:
    case ActionKind::uninstall:
    case ActionKind::stopActivity: return true;
    case ActionKind::item: {
        const Row& row = top().kind == Page::Kind::actions ? *top().origin : rows()[rowIndex];
        const auto command = std::ranges::find(commands_, row.item.id, idOf);
        return command != commands_.end() && command->keepsOpen;
    }
    case ActionKind::extension: {
        const Row& row =
            top().kind == Page::Kind::actions && !rows()[rowIndex].extension.query ? *top().origin : rows()[rowIndex];
        const ExtensionAction& given = row.extension.actions[action.index];
        return given.page || given.keepsOpen || !given.query.empty();
    }
    default: return false;
    }
}

bool Session::act(size_t rowIndex, size_t actionIndex) {
    if (rowIndex >= rows().size() || actionIndex >= rows()[rowIndex].actions.size())
        return false;
    if (rows()[rowIndex].asks && !actionIndex)
        return showActions(rowIndex);
    // Copies, because the rows change.
    const RowAction action = rows()[rowIndex].actions[actionIndex];
    if (top().kind != Page::Kind::actions)
        return perform(Row(rows()[rowIndex]), action, rowIndex);
    // One an extension gave for the file is a row of its own.
    const Row origin = rows()[rowIndex].extension.query ? Row(rows()[rowIndex]) : Row(*top().origin);
    if (action.kind != ActionKind::extension) {
        back();
        return perform(origin, action, rowIndex);
    }
    // An action is done with its list, but a page of an extension lies on top of it. First the action: going back can
    // ask anew, which would forget it.
    const bool page = origin.extension.actions[action.index].page;
    const bool marks = top().origin->actions.empty();
    const bool done = perform(origin, action, rowIndex);
    if (!page && marks)
        marked_.clear();
    if (!page && depth())
        back();
    return done;
}

void Session::offer(size_t choice) {
    const ExtensionRow* const now = offers();
    if (!now || choice >= now->choices.size() || choice == now->chosen)
        return;
    extensions_->choose(*now, choice);
    // Seen at once, before the rows change.
    top().rows.front().extension.chosen = choice;
    for (auto& [handler, rows] : top().given) {
        if (!rows.empty() && !rows.front().extension.choices.empty())
            rows.front().extension.chosen = choice;
    }
}

bool Session::runCommand(const std::string& id, std::string typed) {
    if (loadingCommands_) {
        chosenMeanwhile_ = id;
        return true;
    }
    const auto command = std::ranges::find(commands_, id, idOf);
    if (command == commands_.end())
        return false;
    extensions_->run(*command, std::move(typed));
    return true;
}

std::string Session::typed() const {
    const std::string& query = pages_.front().query;
    const auto [keyword, rest] = splitCommand(query);
    return !keyword.empty() && std::ranges::contains(commands_, keyword, &ExtensionCommand::keyword) ? rest : query;
}

void Session::run(const std::string& title, std::string typed, std::function<void(bool)> done) {
    const auto command = std::ranges::find_if(commands_,
        [&](const ExtensionCommand& command) { return command.keyword.empty() && sameText(command.title, title); });
    if (command != commands_.end())
        return done(runCommand(idOf(*command), std::move(typed)));
    const Item* const item = search_.named(title);
    if (!item)
        return done(false);
    if (const OpenWindow* const window = windowOf(*item); window && showWindow(window->id))
        return done(true);
    openItem(item->id, OpenMode::normal, later(std::move(done)));
}

std::function<void(bool)> Session::later(std::function<void(bool)> done) const {
    // Called on another thread, which can outlive this.
    return [post = callbacks_.post, weak = std::weak_ptr(self_), done = std::move(done)](bool worked) {
        post([weak, done, worked] {
            if (weak.lock())
                done(worked);
        });
    };
}

std::function<void(bool)> Session::opens(std::function<void()> then) {
    return later([this, then = std::move(then)](bool worked) {
        if (worked && then)
            then();
        if (callbacks_.opened)
            callbacks_.opened(worked);
    });
}

void Session::remember(const std::string& id, std::u32string_view query) {
    history_.choose(query, id, now());
    history_.prune(now());
    if (mayWrite("history.tsv"))
        saveHistory(folders_.data / L"history.tsv", history_);
}

// For the same query before all others; otherwise as much as for programs.
UsedFiles Session::usedFiles() const {
    UsedFiles used;
    for (const auto& [id, use] : history_.uses(fold(typed()).letters, now())) {
        if (id.size() < 3 || (id[1] != ':' && !id.starts_with("\\\\")))
            continue;
        const auto share = [](double weight) { return weight / (weight + 1); };
        used.emplace_back(id, std::llround(1e6 * share(use.sameQuery) + 300 * share(use.longerQuery) + 60 * share(use.any)));
    }
    return used;
}

bool Session::perform(const Row& row, const RowAction& action, size_t index) {
    switch (action.kind) {
    case ActionKind::switchTo:
    case ActionKind::open:
    case ActionKind::openAsAdministrator: {
        // The query as it is now: the panel closes meanwhile.
        const auto chosen = [this, id = row.item.id, title = row.title, query = folded_] {
            remember(id, query);
            extensions_->happened("choose", title);
        };
        // A window can have closed since.
        if (action.kind == ActionKind::switchTo && showWindow(row.window))
            chosen();
        else
            openItem(row.item.id, action.kind == ActionKind::openAsAdministrator ? OpenMode::administrator : OpenMode::normal, opens(chosen));
        return true;
    }
    case ActionKind::openOlder: openItem(row.item.older, OpenMode::normal, opens()); return true;
    case ActionKind::openFile:
        openItem(row.item.id, OpenMode::normal, opens([this, learns = row.extension.learn, id = row.item.id, query = fold(typed()).letters] {
            if (learns)
                remember(id, query);
        }));
        return true;
    case ActionKind::closeWindow: return closeWindow(row.window);
    case ActionKind::showInFolder: showInFolder(row.item.path, opens()); return true;
    case ActionKind::copyPath: return copyText(row.item.path);
    case ActionKind::copyOfActivity: {
        const auto known = std::ranges::find(activities_, row.activity, &Activity::id);
        return known != activities_.end() && copyText(known->copy);
    }
    case ActionKind::copyAddress: return copyText(row.item.id);
    case ActionKind::copyResult: return copyText(row.result);
    case ActionKind::pin:
    case ActionKind::unpin:
        if (action.kind == ActionKind::pin)
            pins_.add(folded_, row.item.id);
        else
            pins_.remove(folded_, row.item.id);
        if (mayWrite("pins.tsv"))
            savePins(folders_.data / L"pins.tsv", pins_);
        setQuery(std::string(query()));
        callbacks_.changed();
        return true;
    case ActionKind::command:
    case ActionKind::item: {
        remember(row.item.id, folded_);
        if (action.kind == ActionKind::item) {
            extensions_->happened("choose", row.title);
            return runCommand(row.item.id);
        }
        const auto command = std::ranges::find(commands_, row.item.id, idOf);
        if (command == commands_.end())
            return false;
        setQuery(command->keyword + " ");
        return true;
    }
    case ActionKind::pick: endPick(row.place); return true;
    case ActionKind::update:
        // Later: the panel closes first.
        callbacks_.post([this] {
            if (callbacks_.update)
                callbacks_.update();
        });
        return true;
    case ActionKind::whatsNew: openItem(pageOf(update_), OpenMode::normal, opens()); return true;
    case ActionKind::extensionSettings: {
        const auto command = std::ranges::find(commands_, row.item.id, idOf);
        if (command == commands_.end())
            return false;
        // Later: the panel closes first.
        callbacks_.post([this, name = command->extension] {
            if (callbacks_.settings)
                callbacks_.settings(name);
        });
        return true;
    }
    case ActionKind::uninstall: {
        const auto apps = std::ranges::find(commands_, "apps", &ExtensionCommand::extension);
        if (apps == commands_.end())
            return false;
        setQuery(std::format("{} {}", apps->keyword, row.item.title));
        return true;
    }
    case ActionKind::stopActivity: {
        const auto known = std::ranges::find(activities_, row.activity, &Activity::id);
        if (known == activities_.end())
            return true;
        if (known->state == Activity::State::running)
            stopTask(row.activity);
        else
            activities_.erase(known);
        setQuery(std::string(query()));
        callbacks_.changed();
        return true;
    }
    case ActionKind::extension: {
        const ExtensionAction& given = row.extension.actions[action.index];
        if (given.page) {
            push({.title = row.title,
                .origin = row,
                .left = index,
                .kind = Page::Kind::extension,
                .extension = row.extension.extension,
                .function = given.function});
        } else if (!given.query.empty()) {
            pages_.resize(1);
            setQuery(renamed(given.query));
        } else {
            extensions_->run(row.extension, action.index, action.again);
            if (row.extension.learn && !row.item.id.empty())
                remember(row.item.id, fold(typed()).letters);
        }
        return true;
    }
    }
    return false;
}

// Changes when the configuration or an extension is edited, added or removed. Read on opening, instead of watching.
std::string Session::dataStamp() const {
    std::string stamp;
    std::error_code error;
    const auto add = [&](const std::filesystem::path& file) {
        const auto time = std::filesystem::last_write_time(file, error);
        // Two changes within one tick of Windows' clock have the same time.
        const auto size = error ? 0 : std::filesystem::file_size(file, error);
        if (!error)
            stamp += std::format("{} {} {}\n", toUtf8(file.wstring()), time.time_since_epoch().count(), size);
    };
    add(folders_.data / L"config.lua");
    add(folders_.data / L"settings.lua");
    std::filesystem::recursive_directory_iterator files(folders_.data / L"extensions", error);
    for (; !error && files != std::filesystem::recursive_directory_iterator(); files.increment(error)) {
        if (files->path().extension() == L".lua")
            add(files->path());
    }
    return stamp;
}

void Session::refresh() {
    if (!std::exchange(open_, true)) {
        extensions_->happened("open");
        extensions_->opened();
        if (!depth() && query().empty())
            ask(top());
    }
    if (refreshing_)
        return;
    refreshing_ = true;
    if (refresher_.joinable())
        refresher_.join();
    refresher_ =
        std::thread([this, icons = icons_, before = indexed_, aliases = config_.aliases, stamp = stamp_]() mutable {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            // First, as the panel is already there and Enter should go to them.
            post([this, windows = openWindows()]() mutable { takeWindows(std::move(windows)); });
            if (dataStamp() != stamp) {
                post([this] {
                    // It can have been a change of the launcher's own meanwhile.
                    if (dataStamp() == stamp_)
                        return;
                    // The owner can have written into it. With a mistake there the choices stay as they were.
                    auto choices = loadChoices(folders_.data / L"settings.lua");
                    if (choices)
                        choices_ = std::move(*choices);
                    loadConfiguration();
                    if (!choices && !choices.error().empty()) {
                        config_.problems.push_back(choices.error());
                        log::write(log::Level::warning, "settings.lua", choices.error());
                    }
                    setItems(std::move(indexed_));
                    startExtensions();
                    callbacks_.changed();
                });
            }
            std::vector<Item> items = readWindowsIndex();
            if (!items.empty()) {
                if (items != before) {
                    saveIndex(folders_.cache / L"index.tsv", items);
                    post([this, items]() mutable {
                        setItems(std::move(items));
                        callbacks_.changed();
                    });
                }
                // The files of aliases have icons too.
                applyAliases(items, aliases);
                if (updateIcons(icons, items, [this] { return stopping_.load(); })) {
                    saveIcons(folders_.cache / L"icons.bin", icons);
                    post([this, icons = std::move(icons)]() mutable {
                        icons_ = std::move(icons);
                        callbacks_.changed();
                    });
                }
            }
            if (SUCCEEDED(com))
                CoUninitialize();
            post([this] {
                refreshing_ = false;
                callbacks_.changed();
            });
        });
}

} // namespace launcher
