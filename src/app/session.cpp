#include "app/session.h"

#include "core/hotkey.h"
#include "core/calculator.h"
#include "core/match.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "lua/flow_import.h"
#include "platform/windows_actions.h"
#include "platform/windows_icons.h"
#include "platform/windows_index.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <chrono>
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

bool sameText(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

// How the history knows a command or item.
std::string idOf(const ExtensionCommand& command) {
    return command.keyword.empty() ? std::format("item:{}:{}", command.extension, command.title)
                                   : "command:" + (command.was.empty() ? command.keyword : command.was);
}

} // namespace

Session::Session(Folders folders, Callbacks callbacks)
    : folders_(std::move(folders)), callbacks_(std::move(callbacks)), self_(std::make_shared<Session*>(this)) {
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
    read("settings.lua", loadChoices, choices_);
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

void Session::loadConfiguration() {
    config_ = loadConfig(folders_.data / L"config.lua", choices_);
    stamp_ = dataStamp();
    tellSettings();
}

// For glint.settings and glint.keys.
void Session::tellSettings() {
    if (!extensions_)
        return;
    KeyList keys;
    for (const Key& key : panelKeys())
        keys.emplace_back(key.shortcut, titleOf(key.use));
    extensions_->use(settingsOf(config_), std::move(keys));
}

namespace {

std::string useOf(const ExtensionCommand& command) {
    return command.keyword.empty() ? "run " + command.title : "query " + command.keyword + " ";
}

constexpr std::string_view ofAction = "action ";

// Without what it is about, and one that is taken back is the same one.
std::string_view plainTitle(const RowAction& action) {
    return action.kind == ActionKind::pin || action.kind == ActionKind::unpin ? "Keep on Top" : std::string_view(action.title);
}

} // namespace

std::vector<Session::Key> Session::panelKeys() const {
    std::vector<Key> all;
    for (const auto& [shortcut, use] : usualKeys) {
        if (!config_.keys.contains(std::string(shortcut)))
            all.push_back({std::string(shortcut), std::string(use)});
    }
    for (const auto& [shortcut, use] : usualActionKeys) {
        if (!config_.keys.contains(std::string(shortcut)) &&
            std::ranges::none_of(config_.keys, [&](const auto& own) { return sameText(own.second, use); }))
            all.push_back({std::string(shortcut), std::string(use)});
    }
    for (const ExtensionCommand& command : commands_) {
        if (!command.key.empty() && !config_.keys.contains(command.key) && usualUse(command.key) == useOf(command))
            all.push_back({command.key, useOf(command), command.extension});
    }
    for (const auto& [shortcut, use] : config_.keys) {
        if (!use.empty())
            all.push_back({shortcut, use});
    }
    return all;
}

std::vector<Session::Key> Session::globalKeys() const {
    std::vector<Key> all;
    for (const auto& [shortcut, use] : config_.hotkeys) {
        if (!use.empty() && shortcut != plainShortcut(config_.hotkey))
            all.push_back({shortcut, use});
    }
    for (const ExtensionCommand& command : commands_) {
        // The first one that wants it gets it.
        if (!command.hotkey.empty() && !config_.hotkeys.contains(command.hotkey) &&
            command.hotkey != plainShortcut(config_.hotkey) &&
            !std::ranges::contains(all, command.hotkey, &Key::shortcut))
            all.push_back({command.hotkey, useOf(command), command.extension});
    }
    return all;
}

std::string Session::usualUse(std::string_view shortcut) const {
    if (const auto usual = std::ranges::find(usualKeys, shortcut, &UsualKey::shortcut); usual != std::end(usualKeys))
        return std::string(usual->use);
    const auto command = std::ranges::find(commands_, shortcut, &ExtensionCommand::key);
    return command == commands_.end() || shortcut.empty() ? "" : useOf(*command);
}

std::string Session::usualGlobalUse(std::string_view shortcut) const {
    const auto command = std::ranges::find(commands_, shortcut, &ExtensionCommand::hotkey);
    return command == commands_.end() || shortcut.empty() ? "" : useOf(*command);
}

std::string Session::titleOf(const std::string& use) const {
    if (const auto command = std::ranges::find(panelCommands, use, &PanelCommand::name); command != std::end(panelCommands))
        return std::string(command->title);
    if (const auto command = std::ranges::find(commands_, use.starts_with("query ") ? "query " + renamed(use.substr(6)) : use, useOf); command != commands_.end())
        return command->title;
    const std::string what = use.substr(std::min(use.find(' ') + 1, use.size()));
    return use.starts_with("query ") ? std::format("Type \"{}\"", what) : what;
}

bool Session::knows(const std::string& title) const {
    return std::ranges::any_of(commands_, [&](const auto& command) {
        return command.keyword.empty() && sameText(command.title, title);
    }) || search_.named(title);
}

// Shows the owner's shortcut with an action, and takes away the one it had.
void Session::useOwnKeys(std::vector<RowAction>& actions) const {
    if (config_.keys.empty())
        return;
    for (RowAction& action : actions) {
        const auto own = std::ranges::find_if(config_.keys, [&](const auto& key) {
            return key.second.starts_with(ofAction) &&
                   sameText(std::string_view(key.second).substr(ofAction.size()), plainTitle(action));
        });
        if (own != config_.keys.end())
            action.shortcut = own->first;
        else if (config_.keys.contains(action.shortcut))
            action.shortcut.clear();
    }
}

void Session::choose(const std::string& name, std::optional<std::string> value, bool save) {
    Choices choices = choices_;
    if (value)
        choices[name] = std::move(*value);
    else
        choices.erase(name);
    unsaved_ = choices != std::exchange(choices_, choices) || unsaved_;
    if (save)
        saveChosen();
    const Config before = config_;
    loadConfiguration();
    if (config_.aliases != before.aliases)
        setItems(std::move(indexed_));
    if (config_.extensions != before.extensions)
        startExtensionsSoon();
    callbacks_.changed();
}

void Session::saveChosen() {
    if (!std::exchange(unsaved_, false) || !mayWrite("settings.lua"))
        return;
    saveChoices(folders_.data / L"settings.lua", choices_);
    stamp_ = dataStamp();
}

std::string Session::importFlow() {
    const FlowSettings flow = readFlow(flowSettingsFolder());
    for (const Alias& alias : flow.aliases)
        choose("alias:" + alias.text, alias.target);
    if (!flow.font.empty())
        choose("font", flow.font);
    const Search search(indexed_);
    size_t pins = 0;
    // The one added last comes first.
    for (const auto& [query, title] : std::views::reverse(flow.pins)) {
        const Item* const item = search.named(title);
        if (!item)
            continue;
        pins_.add(fold(query).letters, item->id);
        ++pins;
    }
    if (mayWrite("pins.tsv"))
        savePins(folders_.data / L"pins.tsv", pins_);
    if (flow.aliases.empty() && flow.font.empty() && !pins)
        return "Flow Launcher's settings were not found.";
    return std::format("Taken over: {} aliases, {} of {} programs kept on top{}.", flow.aliases.size(), pins,
        flow.pins.size(), flow.font.empty() ? "" : ", the font " + flow.font);
}

std::vector<Session::ExtensionInfo> Session::extensions() const {
    std::vector<ExtensionInfo> all;
    for (const auto& [name, folder] : findExtensions(extensionFolders())) {
        const auto setting = config_.extensions.find(name);
        ExtensionInfo info{.name = name, .on = setting == config_.extensions.end() || setting->second != "false",
            .own = folder.parent_path() == folders_.data / L"extensions"};
        std::error_code error;
        info.bundled = !info.own || std::filesystem::exists(folders_.extensions / folder.filename() / L"init.lua", error);
        std::ifstream file(folder / L"init.lua");
        const auto keyword = [&](std::string was, std::string now) {
            const auto other = std::ranges::find_if(
                commands_, [&](const auto& command) { return command.keyword == now && command.extension != name; });
            info.keywords.push_back({std::move(was), std::move(now), other == commands_.end() ? "" : other->extension});
        };
        for (const ExtensionCommand& command : commands_) {
            if (command.extension == name && !command.keyword.empty())
                keyword(command.was.empty() ? command.keyword : command.was, command.keyword);
        }
        if (info.on)
            std::ranges::copy_if(options_, std::back_inserter(info.options),
                [&](const auto& option) { return option.extension == name; });
        // One that is switched off is not run, so its file says it.
        const bool known = !info.keywords.empty();
        std::string line;
        bool about = true;
        while (std::getline(file, line)) {
            const size_t start = line.find_first_not_of("- ");
            about = about && line.starts_with("--") && start != std::string::npos;
            if (about)
                info.about += (info.about.empty() ? "" : " ") + line.substr(start);
            else if (known)
                break;
            constexpr std::string_view command = ".command(\"";
            if (const size_t at = line.find(command); at != std::string::npos && line.find_first_of(" (") > at) {
                const std::string_view word = std::string_view(line).substr(at + command.size());
                if (const size_t end = word.find('"'); end != std::string_view::npos && !word.contains('%'))
                    keyword(std::string(word.substr(0, end)), std::string(word.substr(0, end)));
            }
        }
        all.push_back(std::move(info));
    }
    return all;
}

void Session::nameKeyword(const std::string& extension, const std::string& was, const std::string& now) {
    std::map<std::string, std::string> words;
    for (const ExtensionCommand& command : commands_) {
        if (command.extension == extension && !command.was.empty())
            words[command.was] = command.keyword;
    }
    if (now.empty() || now == was)
        words.erase(was);
    else
        words[was] = now;
    choose("option:" + extension + ":keywords", words.empty() ? std::nullopt : std::optional(jsonOf(words)));
}

std::string Session::renamed(std::string query) const {
    const std::string word = splitCommand(query).first;
    if (word.empty() || std::ranges::contains(commands_, word, &ExtensionCommand::keyword))
        return query;
    const auto command = std::ranges::find(commands_, word, &ExtensionCommand::was);
    if (command != commands_.end())
        query.replace(query.find_first_not_of(' '), word.size(), command->keyword);
    return query;
}

std::optional<std::string> Session::modify(const std::string& extension) {
    const std::filesystem::path from = folders_.extensions / toWide(extension), to = folderOf(extension);
    std::error_code error;
    if (std::filesystem::exists(to, error))
        return std::format("There is a folder {} already.", toUtf8(to.wstring()));
    std::filesystem::create_directories(to.parent_path(), error);
    std::filesystem::copy(from, to, std::filesystem::copy_options::recursive, error);
    if (error) {
        // Half of one would count in its place. This made the folder, so nothing of the owner's is in it.
        std::error_code ignored;
        std::filesystem::remove_all(to, ignored);
        return std::format("{} could not be copied: {}", extension, error.message());
    }
    stamp_ = dataStamp();
    startExtensionsSoon();
    return std::nullopt;
}

std::optional<std::string> Session::revert(const std::string& extension) {
    std::error_code error;
    if (!std::filesystem::exists(folders_.extensions / toWide(extension) / L"init.lua", error))
        return std::format("No {} came with Glint.", extension);
    if (!recycle(toUtf8(folderOf(extension).make_preferred().wstring())))
        return std::format("Your {} could not be moved to the recycle bin.", extension);
    stamp_ = dataStamp();
    startExtensionsSoon();
    return std::nullopt;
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
    extensions_.reset();
    // Their pages and rows go with them, and what they were doing.
    pages_.resize(1);
    top().given.clear();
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
                        // Until now the search did not know them.
                        if (again && !query().empty() && !depth()) {
                            top().own.clear();
                            fillSearch(top());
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
            .activity =
                [this, post](Activity activity) {
                    // Each host counts from one.
                    post([this, activity = std::move(activity)]() mutable {
                        activity.id += host_ << 32;
                        takeActivity(std::move(activity));
                    });
                },
            .settings =
                [this, post] {
                    post([this] {
                        if (callbacks_.settings)
                            callbacks_.settings();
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
                        if (!run(title)) {
                            extensionProblems_.push_back(std::format("There is nothing called \"{}\" to start.", title));
                            callbacks_.changed();
                        }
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
        settingsOf(config_), folders_.cache / L"files");
    tellSettings();
    ask(top());
}

void Session::setItems(std::vector<Item> items) {
    indexed_ = std::move(items);
    std::vector<Item> named = indexed_;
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

const OpenWindow* Session::windowOf(const Item& item) const {
    if (item.kind != ItemKind::application)
        return nullptr;
    const std::string_view app = std::string_view(item.id).substr(item.id.rfind('\\') + 1);
    const auto found = std::ranges::find_if(windows_, [&](const OpenWindow& window) {
        return (!window.app.empty() && sameText(window.app, app)) ||
               (!item.path.empty() && sameText(window.program, item.path));
    });
    return found == windows_.end() ? nullptr : &*found;
}

Row Session::rowFor(const Item& item) const {
    Row row;
    row.title = item.title;
    row.item = item;
    row.iconKey = iconKey(item);
    row.pinned = pins_.has(folded_, item.id);
    if (item.kind == ItemKind::command) {
        const auto command =
            std::ranges::find_if(commands_, [&](const ExtensionCommand& command) { return idOf(command) == item.id; });
        if (command != commands_.end()) {
            row.subtitle = command->subtitle;
            row.symbol = command->symbol;
            row.accessory = command->keyword;
            row.iconOf = command->iconOf;
        }
        if (row.symbol.empty())
            row.symbol = "puzzlepiece.extension";
        if (command != commands_.end() && command->keyword.empty()) {
            row.asks = command->confirm;
            row.actions.push_back({ActionKind::item, row.asks ? item.title : "Do It", "arrow.right"});
        } else
            row.actions.push_back({ActionKind::command, "Use", "arrow.right"});
    } else if (const OpenWindow* const window = windowOf(item)) {
        row.running = true;
        row.window = window->id;
        row.actions.push_back({ActionKind::switchTo, "Switch to Window", "macwindow"});
        row.actions.push_back({ActionKind::open, "Open Another", "plus.square", "ctrl+enter"});
    } else {
        row.actions.push_back({ActionKind::open, "Open", "arrow.up.forward.app"});
    }
    switch (item.kind) {
    case ItemKind::application:
        row.subtitle = !item.path.empty() ? item.path : item.id.contains("steam://") ? "Steam game" : "App";
        row.symbol = "app";
        break;
    case ItemKind::extra:
        row.subtitle = !item.path.empty() ? item.path : "Website";
        row.symbol = "doc";
        break;
    case ItemKind::setting:
        row.subtitle = "Windows Settings";
        row.symbol = "gear";
        break;
    case ItemKind::control:
        row.subtitle = "Control Panel";
        row.symbol = "gearshape";
        break;
    case ItemKind::link:
        row.subtitle = item.id;
        row.symbol = item.path.empty() ? "globe" : "doc";
        break;
    case ItemKind::command: break;
    }
    if (item.elevates)
        row.actions.push_back(
            {ActionKind::openAsAdministrator, "Run as Administrator", "lock.shield", "ctrl+shift+enter"});
    if (!item.path.empty()) {
        row.actions.push_back({ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"});
        row.actions.push_back({ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"});
    } else if (item.kind == ItemKind::link) {
        row.actions.push_back({ActionKind::copyAddress, "Copy Address", "doc.on.doc", "ctrl+shift+c"});
    }
    if (row.window)
        row.actions.push_back({ActionKind::closeWindow, "Close Window", "xmark", "ctrl+w"});
    if (item.kind == ItemKind::application && std::ranges::contains(commands_, "apps", &ExtensionCommand::extension))
        row.actions.push_back({ActionKind::uninstall, "Uninstall…", "trash"});
    if (row.pinned)
        row.actions.push_back({ActionKind::unpin, "Remove from Top", "pin.slash", "ctrl+p"});
    else
        row.actions.push_back({ActionKind::pin,
            folded_.empty() ? "Keep on Top" : std::format("Keep on Top for \"{}\"", pages_[0].query), "pin", "ctrl+p"});
    return row;
}

Row Session::rowFor(ExtensionRow given) const {
    Row row;
    row.title = given.title;
    row.subtitle = given.subtitle;
    row.iconFile = given.icon;
    row.iconOf = given.iconOf;
    row.color = given.color;
    row.symbol = given.symbol.empty() ? "puzzlepiece.extension" : given.symbol;
    row.accessory = given.accessory;
    row.progress = given.progress;
    for (size_t i = 0; i < given.actions.size(); ++i) {
        const ExtensionAction& action = given.actions[i];
        row.actions.push_back({ActionKind::extension, action.title,
            action.symbol.empty() && action.page ? "chevron.right" : action.symbol, action.shortcut, i});
    }
    if (!given.file.empty()) {
        if (row.iconOf.empty())
            row.iconOf = given.file;
        if (given.preview == ExtensionPreview())
            given.preview.file = given.file;
        row.item = {.id = given.file, .title = given.title, .path = given.file, .kind = ItemKind::link};
        if (row.actions.empty())
            row.actions.push_back({ActionKind::openFile, "Open", "arrow.up.forward.app"});
        for (RowAction action : {RowAction{ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"},
                 RowAction{ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"}}) {
            if (!std::ranges::contains(row.actions, action.shortcut, &RowAction::shortcut))
                row.actions.push_back(std::move(action));
        }
    }
    row.extension = std::move(given);
    return row;
}

Row Session::rowFor(const Activity& activity) const {
    Row row;
    row.title = activity.title;
    row.subtitle = activity.text;
    row.activity = activity.id;
    switch (activity.state) {
    case Activity::State::running:
        row.symbol = "arrow.triangle.2.circlepath";
        row.progress = activity.progress;
        break;
    case Activity::State::done: row.symbol = "checkmark.circle"; break;
    case Activity::State::failed: row.symbol = "exclamationmark.triangle"; break;
    case Activity::State::gone: break;
    }
    if (!activity.copy.empty())
        row.actions.push_back({ActionKind::copyOfActivity, "Copy", "doc.on.doc"});
    if (activity.state == Activity::State::running) {
        row.asks = activity.copy.empty();
        row.actions.push_back({ActionKind::stopActivity, "Stop", "stop.circle"});
    } else {
        if (!activity.file.empty()) {
            row.iconOf = activity.file;
            // As a file from an alias, so it opens and shows like one.
            row.item = {.id = activity.file, .title = activity.title, .path = activity.file, .kind = ItemKind::link};
            row.actions.push_back({ActionKind::openFile, "Open", "arrow.up.forward.app"});
            row.actions.push_back({ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"});
            row.actions.push_back({ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"});
        }
        row.actions.push_back({ActionKind::stopActivity, "Remove", "xmark"});
    }
    return row;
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
    page.waiting = (page.kind != Page::Kind::actions && page.kind != Page::Kind::tasks) || !file.empty() || all;
    arrange(page);
    if (page.kind == Page::Kind::search && page.query.empty() && !open_)
        page.waiting = false;
    // Even then what was going on for the page before is given up.
    ExtensionHost::Query asked{.number = page.number,
        .text = page.query,
        .extension = page.extension,
        .function = page.function,
        .file = file,
        .program = page.origin && page.origin->item.kind == ItemKind::application,
        .files = all ? marked_ : std::vector<std::string>(),
        .nothing = !page.waiting};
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
    if (page.query.empty()) {
        // What still goes on is shown above the panel.
        for (const Activity& activity : activities_) {
            if (activity.state != Activity::State::running)
                page.own.push_back(rowFor(activity));
        }
    }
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
    }
    const size_t room = static_cast<size_t>(config_.results) - std::min<size_t>(config_.results, page.own.size());
    for (const Result& found : search_.find(page.query, history_, pins_, now(), room))
        page.own.push_back(rowFor(*found.item));
}

void Session::arrange(Page& page) {
    page.rows = page.own;
    for (const auto& [handler, rows] : page.given)
        page.rows.append_range(rows);
    for (Row& row : page.rows)
        useOwnKeys(row.actions);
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
    Page& search = pages_.front();
    if (search.query.empty()) {
        search.own.clear();
        fillSearch(search);
        arrange(search);
    }
    if (top().kind == Page::Kind::tasks)
        ask(top());
    callbacks_.changed();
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

void Session::reset() {
    pages_.resize(1);
    marked_.clear();
    setQuery("");
}

void Session::close() {
    if (std::exchange(open_, false))
        extensions_->happened("close");
    extensions_->closed();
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
    switch (action.kind) {
    case ActionKind::pin:
    case ActionKind::unpin:
    case ActionKind::command:
    case ActionKind::uninstall:
    case ActionKind::stopActivity: return true;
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

bool Session::runCommand(const std::string& id) {
    if (loadingCommands_) {
        chosenMeanwhile_ = id;
        return true;
    }
    const auto command = std::ranges::find(commands_, id, idOf);
    if (command == commands_.end())
        return false;
    extensions_->run(*command);
    return true;
}

bool Session::run(const std::string& title) {
    const auto command = std::ranges::find_if(commands_,
        [&](const ExtensionCommand& command) { return command.keyword.empty() && sameText(command.title, title); });
    if (command != commands_.end())
        return runCommand(idOf(*command));
    const Item* const item = search_.named(title);
    if (!item)
        return false;
    const OpenWindow* const window = windowOf(*item);
    return (window && showWindow(window->id)) || openItem(item->id, OpenMode::normal);
}

void Session::remember(const std::string& id) {
    history_.choose(folded_, id, now());
    history_.prune(now());
    if (mayWrite("history.tsv"))
        saveHistory(folders_.data / L"history.tsv", history_);
}

bool Session::perform(const Row& row, const RowAction& action, size_t index) {
    switch (action.kind) {
    case ActionKind::switchTo:
    case ActionKind::open:
    case ActionKind::openAsAdministrator: {
        // A window can have closed since.
        const bool shown = action.kind == ActionKind::switchTo && showWindow(row.window);
        const OpenMode mode =
            action.kind == ActionKind::openAsAdministrator ? OpenMode::administrator : OpenMode::normal;
        if (!shown && !openItem(row.item.id, mode))
            return false;
        remember(row.item.id);
        extensions_->happened("choose", row.title);
        return true;
    }
    case ActionKind::openFile: return openItem(row.item.id, OpenMode::normal);
    case ActionKind::closeWindow: return closeWindow(row.window);
    case ActionKind::showInFolder: return showInFolder(row.item.path);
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
        remember(row.item.id);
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
            extensions_->run(row.extension, action.index);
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
                    if (!choices && !choices.error().empty())
                        config_.problems.push_back(choices.error());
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
