#include "lua/extension.h"
#include "lua/api.h"

#include "core/hotkey.h"
#include "core/shown_text.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "platform/windows_clipboard.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <format>
#include <utility>

namespace launcher {

using namespace std::chrono_literals;

Extension::Extension(std::string name, const std::filesystem::path& folder, size_t index, ExtensionHost& host)
    : name(std::move(name)), index(index), host(host), lua(folder, [this](std::string text) { report(text, log::Level::info); }) {}

namespace {

// The functions of pills are kept like those of queries, with numbers that no query has.
constexpr uint64_t ofPill = uint64_t(1) << 63;
uint64_t pillNumber(size_t pill, uint32_t round) { return ofPill | static_cast<uint64_t>(pill) << 32 | round; }

double numberField(lua_State* state, const char* name, double otherwise) {
    lua_pushstring(state, name);
    lua_rawget(state, -2);
    const double number = lua_isnumber(state, -1) ? lua_tonumber(state, -1) : otherwise;
    lua_pop(state, 1);
    return number;
}

// An action of the table on top with "confirm" becomes a page with the same action as its only row.
void askFirst(lua_State* state, const std::string& title) {
    const int row = lua_gettop(state);
    for (const char* const field : {"confirm", "action", "symbol"}) {
        lua_pushstring(state, field);
        lua_rawget(state, row);
    }
    if (!lua_toboolean(state, -3) || !lua_isfunction(state, -2)) {
        lua_pop(state, 3);
        return;
    }
    lua_pushlstring(state, title.data(), title.size());
    lua_pushcclosure(state, [](lua_State* state) {
        lua_createtable(state, 1, 0);
        lua_createtable(state, 0, 5);
        constexpr std::pair<const char*, int> given[] = {{"subtitle", 1}, {"action", 2}, {"symbol", 3}, {"title", 4}, {"actionTitle", 4}};
        for (const auto& [name, value] : given) {
            // Only a text says more; true just asks.
            if (value == 1 && lua_type(state, lua_upvalueindex(1)) != LUA_TSTRING)
                continue;
            lua_pushvalue(state, lua_upvalueindex(value));
            lua_setfield(state, -2, name);
        }
        lua_rawseti(state, -2, 1);
        return 1;
    }, 4);
    lua_setfield(state, -2, "page");
}

} // namespace

bool booleanField(lua_State* state, const char* name) {
    lua_pushstring(state, name);
    lua_rawget(state, -2);
    const bool value = lua_toboolean(state, -1);
    lua_pop(state, 1);
    return value;
}

std::vector<ExtensionRow> Extension::readRows(lua_State* state, uint64_t query) {
    std::vector<ExtensionRow> rows;
    if (!lua_istable(state, -1)) {
        if (!lua_isnoneornil(state, -1))
            report("a query has to return a list of rows");
        return rows;
    }
    std::vector<int>& kept = functions[query];
    // The function in a field of the table on top, or 0.
    const auto function = [&](const char* field) {
        lua_pushstring(state, field);
        lua_rawget(state, -2);
        if (!lua_isfunction(state, -1)) {
            lua_pop(state, 1);
            return 0;
        }
        kept.push_back(luaL_ref(state, LUA_REGISTRYINDEX));
        return kept.back();
    };
    const auto filePath = [&](const char* field) {
        const std::string file = stringField(state, field);
        return file.empty() || file.starts_with("https://") ? file : toUtf8Text((lua.folder() / std::u8string(file.begin(), file.end())).make_preferred());
    };
    // The action described by the table on top, which can be the row itself.
    const auto readAction = [&](std::string title, std::vector<ExtensionAction>& actions) {
        askFirst(state, title);
        ExtensionAction action{.title = std::move(title),
            .symbol = stringField(state, "symbol"),
            .shortcut = plainShortcut(stringField(state, "shortcut")),
            .query = stringField(state, "query"),
            .keepsOpen = booleanField(state, "keepOpen"),
            .again = booleanField(state, "again")};
        if ((action.function = function("page")))
            action.page = true, action.again = false;
        else
            action.function = function("action");
        if (action.function || !action.query.empty())
            actions.push_back(std::move(action));
    };

    const size_t count = std::min<size_t>(lua_objlen(state, -1), 300);
    const auto columns = static_cast<size_t>(std::clamp(numberField(state, "columns", 0), 0.0, 12.0));
    for (size_t i = 1; i <= count; ++i) {
        lua_rawgeti(state, -1, static_cast<int>(i));
        if (lua_istable(state, -1)) {
            ExtensionRow row{.title = stringField(state, "title"),
                .subtitle = stringField(state, "subtitle"),
                .icon = filePath("icon"),
                .iconOf = stringField(state, "iconOf"),
                .symbol = stringField(state, "symbol"),
                .color = stringField(state, "color"),
                .tag = stringField(state, "tag"),
                .accessory = stringField(state, "accessory"),
                .info = stringField(state, "info"),
                .progress = numberField(state, "progress", -1),
                .pinned = booleanField(state, "pinned"),
                .file = filePath("file"),
                .selected = booleanField(state, "selected"),
                .learn = booleanField(state, "learn"),
                .expires = numberField(state, "expires", 0),
                .columns = columns,
                .extension = index,
                .query = query};
            lua_pushstring(state, "content");
            lua_rawget(state, -2);
            if (lua_istable(state, -1)) {
                row.content = {.lines = static_cast<int>(std::clamp(numberField(state, "lines", 3), 1.0, 10.0)),
                    .image = filePath("image"),
                    .width = static_cast<int>(std::clamp(numberField(state, "width", 0), 0.0, 100000.0)),
                    .height = static_cast<int>(std::clamp(numberField(state, "height", 0), 0.0, 100000.0))};
                row.content.text = shownText(stringField(state, "text"), static_cast<size_t>(row.content.lines));
                lua_pushstring(state, "files");
                lua_rawget(state, -2);
                if (lua_istable(state, -1))
                    row.content.files = texts(state, lua_gettop(state));
                lua_pop(state, 1);
                if (!row.content.image.empty() && (!row.content.width || !row.content.height)) {
                    report("a picture in a row without its width and height");
                    row.content.image.clear();
                }
            }
            lua_pop(state, 1);
            lua_pushstring(state, "preview");
            lua_rawget(state, -2);
            if (lua_istable(state, -1)) {
                // true, or "lua".
                const std::string code = stringField(state, "code");
                row.preview = {filePath("file"), stringField(state, "text"), booleanField(state, "code"), code == "lua", booleanField(state, "open")};
                lua_pushstring(state, "open");
                lua_rawget(state, -2);
                if (lua_isboolean(state, -1) && !lua_toboolean(state, -1))
                    row.opensPreview = false;
                lua_pop(state, 1);
                lua_pushstring(state, "facts");
                lua_rawget(state, -2);
                if (lua_istable(state, -1)) {
                    for (int j = 1; j <= static_cast<int>(std::min<size_t>(lua_objlen(state, -1), 20)); ++j) {
                        lua_rawgeti(state, -1, j);
                        if (lua_istable(state, -1)) {
                            if (std::vector<std::string> fact = texts(state, lua_gettop(state)); fact.size() == 2)
                                row.preview.facts.emplace_back(std::move(fact[0]), std::move(fact[1]));
                        }
                        lua_pop(state, 1);
                    }
                }
                lua_pop(state, 1);
            } else if (lua_isstring(state, -1)) {
                row.preview.text = lua_tostring(state, -1);
            } else if (lua_isboolean(state, -1)) {
                row.opensPreview = lua_toboolean(state, -1);
            }
            if (opensPreview)
                row.opensPreview = opensPreview;
            lua_pop(state, 1);

            std::string title = stringField(state, "actionTitle");
            const size_t before = row.actions.size();
            readAction(title.empty() ? "Open" : std::move(title), row.actions);
            // The symbol of the table is the row's here.
            if (row.actions.size() > before)
                row.actions.back().symbol.clear();
            lua_pushstring(state, "actions");
            lua_rawget(state, -2);
            if (lua_istable(state, -1)) {
                const size_t more = std::min<size_t>(lua_objlen(state, -1), 30);
                for (size_t j = 1; j <= more; ++j) {
                    lua_rawgeti(state, -1, static_cast<int>(j));
                    if (lua_istable(state, -1))
                        readAction(stringField(state, "title"), row.actions);
                    lua_pop(state, 1);
                }
            }
            lua_pop(state, 1);
            if (row.title.empty())
                report("a row without a title");
            else
                rows.push_back(std::move(row));
        }
        lua_pop(state, 1);
    }
    lua_pushstring(state, "choices");
    lua_rawget(state, -2);
    if (lua_istable(state, -1) && !rows.empty()) {
        std::vector<ExtensionAction>& choices = rows.front().choices;
        for (int i = 1; i <= static_cast<int>(std::min<size_t>(lua_objlen(state, -1), 5)); ++i) {
            lua_rawgeti(state, -1, i);
            if (lua_istable(state, -1))
                readAction(stringField(state, "title"), choices);
            lua_pop(state, 1);
        }
        for (ExtensionAction& choice : choices)
            choice.keepsOpen = true;
        const double chosen = numberField(state, "chosen", 1);
        rows.front().chosen = chosen >= 1 && chosen <= static_cast<double>(choices.size()) ? static_cast<size_t>(chosen) - 1 : 0;
    }
    lua_pop(state, 1);
    return rows;
}

void Extension::keep(const std::set<uint64_t>& wanted) {
    std::erase_if(functions, [&](const auto& entry) {
        if (wanted.contains(entry.first) || entry.first & ofPill)
            return false;
        for (const int function : entry.second)
            luaL_unref(lua.get(), LUA_REGISTRYINDEX, function);
        return true;
    });
}

std::pair<std::string, std::string> splitCommand(std::string_view text) {
    text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
    const size_t end = text.find(' ');
    if (end == std::string_view::npos)
        return {};
    std::string keyword(text.substr(0, end));
    for (char& c : keyword)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    text.remove_prefix(std::min(text.find_first_not_of(' ', end), text.size()));
    return {std::move(keyword), std::string(text)};
}

ExtensionHost::ExtensionHost(
    std::vector<std::filesystem::path> folders, std::filesystem::path storage, Settings settings, Callbacks callbacks,
    Settings launcherSettings, std::filesystem::path cache, std::shared_ptr<ClipboardHistory> clipboard)
    : folders_(std::move(folders)),
      storage_(std::move(storage)),
      settings_(std::move(settings)),
      files_(std::move(cache)),
      callbacks_(std::move(callbacks)),
      clipboard_(std::move(clipboard)),
      launcherSettings_(std::move(launcherSettings)),
      thread_([this] { work(); }) {}

ExtensionHost::~ExtensionHost() {
    stop_ = true;
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void ExtensionHost::query(Query query) {
    newest_ = query.number;
    {
        const std::lock_guard lock(mutex_);
        next_ = std::move(query);
    }
    wake_.notify_one();
}

void ExtensionHost::run(const ExtensionRow& row, size_t action, bool again) {
    if (action >= row.actions.size())
        return;
    {
        const std::lock_guard lock(mutex_);
        runs_.push_back({row.extension, row.query, row.actions[action], {}, again || row.actions[action].keepsOpen});
    }
    wake_.notify_one();
}

void ExtensionHost::choose(const ExtensionRow& row, size_t choice) {
    if (choice >= row.choices.size())
        return;
    {
        const std::lock_guard lock(mutex_);
        runs_.push_back({row.extension, row.query, row.choices[choice]});
    }
    wake_.notify_one();
}

void ExtensionHost::run(const ExtensionCommand& item, std::string typed) {
    {
        const std::lock_guard lock(mutex_);
        runs_.push_back({item.index, 0, {.function = item.function}, std::move(typed), item.keepsOpen});
    }
    wake_.notify_one();
}

void ExtensionHost::run(const ExtensionOption& button) {
    run(ExtensionCommand{.function = button.function, .index = button.index});
}

void ExtensionHost::closed() {
    files_.forget();
    if (clipboard_)
        clipboard_->forget();
    {
        const std::lock_guard lock(mutex_);
        turned_ = false;
    }
    wake_.notify_one();
}

void ExtensionHost::opened() {
    {
        const std::lock_guard lock(mutex_);
        turned_ = true;
    }
    wake_.notify_one();
}

void ExtensionHost::happened(std::string event, std::string about) {
    // Nearly always nobody is interested, and then the thread sleeps on.
    if (!hooked_)
        return;
    {
        const std::lock_guard lock(mutex_);
        happened_.emplace_back(std::move(event), std::move(about));
    }
    wake_.notify_one();
}

void ExtensionHost::choose(std::string name, std::optional<std::string> value) {
    // So the next line can read it. What really counts comes with use a moment later.
    {
        const std::lock_guard lock(mutex_);
        launcherSettings_[name] = value ? *value : settingsOf({})[name];
    }
    if (callbacks_.choose)
        callbacks_.choose(std::move(name), std::move(value));
}

void ExtensionHost::stop(uint64_t activity) {
    {
        const std::lock_guard lock(mutex_);
        stops_.push_back(activity);
    }
    wake_.notify_one();
}

void ExtensionHost::post(Event event) {
    {
        const std::lock_guard lock(mutex_);
        events_.push_back(std::move(event));
    }
    wake_.notify_one();
}

void ExtensionHost::work() {
    // For opening programs through the shell.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    load();
    while (true) {
        std::deque<Event> events;
        std::deque<Run> runs;
        std::vector<uint64_t> stops;
        std::vector<std::pair<std::string, std::string>> happened;
        std::optional<Query> query;
        std::optional<bool> turned;
        {
            std::unique_lock lock(mutex_);
            const auto something = [this] {
                return stopping_ || next_ || turned_ || !runs_.empty() || !events_.empty() || !stops_.empty() || !happened_.empty();
            };
            const auto due = pills_.empty() ? never : std::ranges::min(pills_, {}, &Pill::next).next;
            if (due == never)
                wake_.wait(lock, something);
            else
                wake_.wait_until(lock, due, something);
            turned = std::exchange(turned_, std::nullopt);
            if (stopping_)
                break;
            events.swap(events_);
            runs.swap(runs_);
            stops.swap(stops_);
            happened.swap(happened_);
            query = std::exchange(next_, std::nullopt);
        }
        for (const uint64_t id : stops) {
            if (const auto found = tasks_.find(id); found != tasks_.end()) {
                if (found->second->activity) {
                    found->second->activity->state = Activity::State::failed;
                    found->second->activity->text = "Stopped";
                }
                finish(id);
            }
        }
        for (const Event& event : events)
            take(event);
        // Before the query, which can make their rows old.
        for (const Run& run : runs)
            act(run);
        for (const auto& [event, about] : happened) {
            for (const auto& extension : extensions_) {
                if (const auto hooks = extension->hooks.find(event); hooks != extension->hooks.end())
                    for (const int function : hooks->second)
                        start(*extension, function, &about, 0, 0, false);
            }
        }
        if (query)
            answer(std::move(*query));
        if (turned)
            turn(*turned);
        for (size_t i = 0; i < pills_.size(); ++i) {
            if (pills_[i].next <= std::chrono::steady_clock::now())
                askPill(i, false, false);
        }
    }
    for (auto& [id, wait] : waits_)
        wait.request_stop();
    files_.forget();
    waits_.clear();
    tasks_.clear();
    extensions_.clear();
    if (SUCCEEDED(com))
        CoUninitialize();
}

std::map<std::string, std::filesystem::path> findExtensions(const std::vector<std::filesystem::path>& folders) {
    std::map<std::string, std::filesystem::path> found;
    for (const std::filesystem::path& folder : folders) {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
            if (std::filesystem::exists(entry.path() / "init.lua", error))
                found[toUtf8Text(entry.path().filename())] = entry.path();
        }
    }
    return found;
}

void ExtensionHost::load(
    const std::string& name, const std::filesystem::path& file, std::vector<ExtensionCommand>& commands,
    std::vector<ExtensionOption>& options) {
    auto extension = std::make_unique<Extension>(name, file.parent_path(), extensions_.size(), *this);
    ExtensionApi::install(*extension);
    const bool config = file.filename() == "config.lua";
    if (config)
        ExtensionApi::withoutSettings(*extension);
    extension->givesSettings = config;
    const LuaState::Call loaded = extension->lua.run(file, 5s, [this] { return stop_.load(); });
    extension->givesSettings = false;
    // What is wrong in config.lua is said where its settings are read.
    if (loaded.outcome == LuaState::Outcome::failed && !config)
        extension->report(loaded.error);
    if (loaded.outcome != LuaState::Outcome::done)
        return;
    for (const auto& [keyword, command] : extension->commands)
        commands.push_back(command.shown);
    commands.append_range(extension->items);
    options.append_range(extension->options);
    for (const auto& [function, every] : extension->pills)
        pills_.push_back({.extension = extension->index, .function = function, .every = std::chrono::duration<double>(every)});
    extensions_.push_back(std::move(extension));
}

void ExtensionHost::load() {
    constexpr std::string_view ownCommands[] = {
        ".command", ".item", ".query", ".fileActions", ".filesActions", ".home", ".pill", ".on("};
    std::vector<ExtensionCommand> commands;
    std::vector<ExtensionOption> options;
    for (const auto& [name, folder] : findExtensions(folders_)) {
        if (stop_)
            return;
        if (const auto setting = settings_.find(name); setting != settings_.end() && setting->second == "false")
            continue;
        load(name, folder / "init.lua", commands, options);
    }
    const std::filesystem::path config = storage_.parent_path() / "config.lua";
    if (const auto content = readFile(config);
        content && std::ranges::any_of(ownCommands, [&](const auto& name) { return content->contains(name); }))
        load("config", config, commands, options);
    hooked_ = std::ranges::any_of(extensions_, [](const auto& extension) { return !extension->hooks.empty(); });
    findsFiles_ = std::ranges::any_of(extensions_, [](const auto& extension) { return extension->findsFiles; });
    if (callbacks_.recordClipboard)
        callbacks_.recordClipboard(recorded_);
    if (callbacks_.options)
        callbacks_.options(std::move(options));
    callbacks_.commands(std::move(commands));
}

void ExtensionHost::answer(Query query) {
    // What is still going on for the query before is given up.
    std::vector<uint64_t> old;
    for (const auto& [id, task] : tasks_) {
        if (task->query)
            old.push_back(id);
    }
    current_ = 0;
    for (const uint64_t id : old)
        finish(id);
    std::set<uint64_t> kept(query.kept.begin(), query.kept.end());
    kept.insert(query.number);
    for (const auto& extension : extensions_)
        extension->keep(kept);
    if (query.nothing)
        return;
    used_ = std::move(query.used);

    size_t handler = 0;
    if (!query.files.empty()) {
        for (const auto& extension : extensions_) {
            for (const int function : extension->filesActions)
                start(*extension, function, nullptr, query.number, handler++, false, std::nullopt, &query.files);
        }
    } else if (!query.file.empty()) {
        std::error_code error;
        const bool folder =
            std::filesystem::is_directory(std::u8string(query.file.begin(), query.file.end()), error);
        for (const auto& extension : extensions_) {
            for (const int function : extension->fileActions)
                start(*extension, function, &query.file, query.number, handler++, false, folder, nullptr, query.program);
        }
    } else if (query.function) {
        // The page can be from before the extensions were loaded again.
        if (query.extension < extensions_.size() &&
            std::ranges::any_of(
                extensions_[query.extension]->functions,
                [&](const auto& known) { return std::ranges::contains(known.second, query.function); }))
            start(*extensions_[query.extension], query.function, &query.text, query.number, handler, false);
    } else {
        const auto [keyword, argument] = splitCommand(query.text);
        const std::string whole = query.text.substr(std::min(query.text.find_first_not_of(' '), query.text.size()));
        for (const auto& extension : extensions_) {
            if (const auto command = extension->commands.find(keyword); command != extension->commands.end())
                start(*extension, command->second.function, &argument, query.number, handler++, false);
        }
        if (!handler) {
            for (const auto& extension : extensions_) {
                for (const int function : whole.empty() ? extension->homes : extension->queries)
                    start(*extension, function, &whole, query.number, handler++, false);
            }
        }
    }
    // Only now, because a handler that ended at once was not the last one.
    current_ = query.number;
    if (std::ranges::none_of(tasks_, [&](const auto& task) { return task.second->query == query.number; }))
        callbacks_.answered(query.number);
}

void ExtensionHost::act(const Run& run) {
    // A row can be from before the extensions were loaded again.
    if (run.extension >= extensions_.size() || !run.action.function)
        return;
    Extension& extension = *extensions_[run.extension];
    if (!run.query) {
        if (std::ranges::contains(extension.items, run.action.function, &ExtensionCommand::function) ||
            std::ranges::contains(extension.options, run.action.function, &ExtensionOption::function))
            start(extension, run.action.function, run.typed.empty() ? nullptr : &run.typed, 0, 0, false,
                std::nullopt, nullptr, false, run.stays);
        return;
    }
    const std::optional<size_t> pill = run.query & ofPill ? std::optional((run.query & ~ofPill) >> 32) : std::nullopt;
    const auto known = extension.functions.find(run.query);
    if (known != extension.functions.end() && std::ranges::contains(known->second, run.action.function))
        start(extension, run.action.function, nullptr, 0, 0, run.action.keepsOpen, std::nullopt, nullptr, false,
            run.stays, pill);
}

void ExtensionHost::start(Extension& extension, int function, const std::string* text, uint64_t query, size_t handler,
    bool keepsOpen, std::optional<bool> folder, const std::vector<std::string>* files, bool program, bool stays,
    std::optional<size_t> pillAfter) {
    if (stop_ || (query && newest_ != query))
        return;
    auto task = std::make_unique<ExtensionTask>();
    task->id = ++nextTask_;
    task->extension = &extension;
    task->query = query;
    task->handler = handler;
    task->keepsOpen = keepsOpen;
    task->stays = stays;
    task->pillAfter = pillAfter;
    task->thread = lua_newthread(extension.lua.get());
    task->reference = luaL_ref(extension.lua.get(), LUA_REGISTRYINDEX);
    lua_rawgeti(task->thread, LUA_REGISTRYINDEX, function);
    if (text)
        lua_pushlstring(task->thread, text->data(), text->size());
    if (folder) {
        lua_pushboolean(task->thread, *folder);
        lua_pushboolean(task->thread, program);
    }
    if (files) {
        lua_createtable(task->thread, static_cast<int>(files->size()), 0);
        for (int i = 0; const std::string& file : *files) {
            lua_pushlstring(task->thread, file.data(), file.size());
            lua_rawseti(task->thread, -2, ++i);
        }
    }
    const uint64_t id = task->id;
    tasks_.emplace(id, std::move(task));
    go(id, (text ? 1 : 0) + (folder ? 2 : 0) + (files ? 1 : 0));
}

void ExtensionHost::turn(bool open) {
    open_ = open;
    if (open) {
        for (size_t i = 0; i < pills_.size(); ++i)
            askPill(i, true, true);
        return;
    }
    std::vector<uint64_t> asked;
    for (const auto& [id, task] : tasks_) {
        if (task->pill)
            asked.push_back(id);
    }
    for (const uint64_t id : asked)
        finish(id);
    for (Pill& pill : pills_)
        pill.next = never;
}

void ExtensionHost::askPill(size_t number, bool opening, bool anew) {
    Pill& pill = pills_[number];
    if (pill.failed || stop_)
        return;
    if (const auto asked = std::ranges::find_if(tasks_, [&](const auto& task) { return task.second->pill == number; });
        asked != tasks_.end()) {
        if (!anew)
            return;
        finish(asked->first);
    }
    pill.next = never; // until it has answered
    Extension& extension = *extensions_[pill.extension];
    auto task = std::make_unique<ExtensionTask>();
    const uint64_t id = task->id = ++nextTask_;
    task->extension = &extension;
    task->pill = number;
    task->thread = lua_newthread(extension.lua.get());
    task->reference = luaL_ref(extension.lua.get(), LUA_REGISTRYINDEX);
    lua_rawgeti(task->thread, LUA_REGISTRYINDEX, pill.function);
    lua_pushboolean(task->thread, opening);
    tasks_.emplace(id, std::move(task));
    go(id, 1);
}

void ExtensionHost::answerPill(ExtensionTask& task) {
    Pill& pill = pills_[*task.pill];
    Extension& extension = *task.extension;
    lua_State* const state = task.thread;
    lua_settop(state, 1);
    std::optional<ExtensionRow> shown;
    if (!lua_isnil(state, 1)) {
        // As a list of one row.
        lua_createtable(state, 1, 0);
        lua_pushvalue(state, 1);
        lua_rawseti(state, 2, 1);
        std::vector<ExtensionRow> rows = extension.readRows(state, pillNumber(*task.pill, ++pill.round));
        if (rows.empty()) {
            if (!lua_istable(state, 1))
                extension.report("a pill has to be a table like a row, or nil");
            pill.failed = true;
        }
        else
            shown = std::move(rows.front());
        // One that is being clicked can be a little older.
        if (const auto old = extension.functions.extract(pillNumber(*task.pill, pill.round - 3))) {
            for (const int function : old.mapped())
                luaL_unref(state, LUA_REGISTRYINDEX, function);
        }
    }
    if (callbacks_.pill)
        callbacks_.pill(*task.pill, std::move(shown));
}

void ExtensionHost::go(uint64_t id, int arguments) {
    ExtensionTask& task = *tasks_.at(id);
    Extension& extension = *task.extension;
    extension.running = &task;
    extension.wait = {};
    const LuaState::Call call = extension.lua.resume(
        task.thread, arguments, task.query || task.pill ? 1s : 10s, [&] { return stop_ || (task.query && newest_ != task.query); });
    extension.running = nullptr;
    if (call.outcome == LuaState::Outcome::waiting) {
        if (LuaWait wait = std::exchange(extension.wait, {})) {
            waits_[id] = std::jthread([this, id, wait = std::move(wait)](std::stop_token stop) {
                Event end{.task = id};
                end.results = wait(stop, [&](std::string line) { post({.task = id, .line = std::move(line)}); });
                post(std::move(end));
            });
            return;
        }
        extension.report("coroutine.yield outside a coroutine of its own");
    } else if (call.outcome == LuaState::Outcome::failed) {
        extension.report(call.error);
        if (task.activity) {
            task.activity->state = Activity::State::failed;
            task.activity->text = call.error.substr(0, call.error.find('\n'));
        }
    } else if (call.outcome == LuaState::Outcome::done && task.query) {
        lua_settop(task.thread, 1);
        // Nothing returned leaves the rows that glint.show gave.
        if (!lua_isnil(task.thread, 1))
            callbacks_.rows(task.query, task.handler, extension.readRows(task.thread, task.query));
    }
    if (task.pill && call.outcome == LuaState::Outcome::done) {
        answerPill(task);
    } else if (task.pill && !stop_) {
        // It would fail again each time.
        pills_[*task.pill].failed = true;
        if (callbacks_.pill)
            callbacks_.pill(*task.pill, std::nullopt);
    }
    finish(id);
}

void ExtensionHost::finish(uint64_t id) {
    const std::unique_ptr<ExtensionTask> task = std::move(tasks_.extract(id).mapped());
    if (const auto wait = waits_.find(id); wait != waits_.end())
        wait->second.request_stop();
    if (task->activity) {
        if (task->activity->state == Activity::State::running)
            task->activity->state = Activity::State::done;
        callbacks_.activity(*task->activity);
    }
    lua_State* const state = task->extension->lua.get();
    if (task->lineFunction)
        luaL_unref(state, LUA_REGISTRYINDEX, task->lineFunction);
    luaL_unref(state, LUA_REGISTRYINDEX, task->reference);
    if (task->keepsOpen)
        callbacks_.acted();
    if (Pill* const pill = task->pill ? &pills_[*task->pill] : nullptr; pill && open_ && !pill->failed && pill->every.count() > 0)
        pill->next = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(pill->every);
    if (task->pillAfter && open_)
        askPill(*task->pillAfter, false, true);
    if (task->query && task->query == current_ &&
        std::ranges::none_of(tasks_, [&](const auto& other) { return other.second->query == task->query; }))
        callbacks_.answered(task->query);
}

void ExtensionHost::take(const Event& event) {
    const auto found = tasks_.find(event.task);
    if (event.line) {
        if (found == tasks_.end() || !found->second->lineFunction)
            return;
        ExtensionTask& task = *found->second;
        Extension& extension = *task.extension;
        lua_State* const state = extension.lua.get();
        lua_rawgeti(state, LUA_REGISTRYINDEX, task.lineFunction);
        lua_pushlstring(state, event.line->data(), event.line->size());
        extension.running = &task;
        const LuaState::Call call = extension.lua.call(1, 0, 1s, [this] { return stop_.load(); });
        extension.running = nullptr;
        if (call.outcome == LuaState::Outcome::failed)
            extension.report(call.error);
        return;
    }
    waits_.erase(event.task); // it has just ended, so this does not wait
    if (found == tasks_.end())
        return;
    if (found->second->lineFunction)
        luaL_unref(
            found->second->extension->lua.get(), LUA_REGISTRYINDEX, std::exchange(found->second->lineFunction, 0));
    lua_checkstack(found->second->thread, 20);
    go(event.task, event.results(found->second->thread));
}

} // namespace launcher
