#pragma once

// Of the extension host and the functions it gives to Lua.

#include "core/log.h"
#include "lua/extension_host.h"
#include "lua/state.h"

#include <set>
#include <stop_token>

namespace launcher {

// What a function that waits does, on a thread of its own. It gives what to push as the function's results.
using LuaResults = std::function<int(lua_State*)>;
using LuaWait = std::function<LuaResults(std::stop_token stop, const std::function<void(std::string)>& line)>;

struct ExtensionTask {
    uint64_t id = 0;
    Extension* extension = nullptr;
    lua_State* thread = nullptr;
    int reference = 0;  // keeps the thread
    uint64_t query = 0; // 0 for an action
    size_t handler = 0;
    bool keepsOpen = false;
    bool stays = false; // the panel is open meanwhile
    int lineFunction = 0;
    std::optional<size_t> pill;      // what it answers
    std::optional<size_t> pillAfter; // to ask when this has ended, because it was one of its buttons
    std::optional<Activity> activity;
};

class Extension {
public:
    Extension(std::string name, const std::filesystem::path& folder, size_t index, ExtensionHost& host);

    const ExtensionHost::Settings& settings() const { return host.settings_; }
    FileSearch& files() const { return host.files_; }
    const UsedFiles& usedFiles() const { return host.used_; }
    const std::shared_ptr<ClipboardHistory>& clipboard() const { return host.clipboard_; }
    void recordClipboard(ClipLimits limits) const { host.recorded_ = limits; }
    const ExtensionHost::Callbacks& callbacks() const { return host.callbacks_; }
    void report(std::string_view text, log::Level level = log::Level::error) const {
        log::write(level, name, text);
        host.callbacks_.report(name + ": " + std::string(text));
    }

    // Reads the rows on the top of the stack, and keeps their functions for the query. Leaves the stack as it was.
    std::vector<ExtensionRow> readRows(lua_State* state, uint64_t query);
    // Forgets the functions of all other queries.
    void keep(const std::set<uint64_t>& queries);

    struct Command {
        ExtensionCommand shown;
        int function = 0;
    };

    std::string name;
    bool givesSettings = false; // config.lua, while it runs
    size_t index;
    ExtensionHost& host;
    LuaState lua;
    std::map<std::string, Command> commands; // by keyword
    std::vector<ExtensionCommand> items;
    std::vector<ExtensionOption> options;
    std::map<std::string, std::string> words; // that the owner has given for its keywords
    std::optional<bool> opensPreview; // as the owner has it for its rows
    std::vector<int> queries;
    bool findsFiles = false; // one of them, as it says
    std::vector<int> fileActions;
    std::vector<int> filesActions; // for several at once
    std::vector<int> homes;
    std::vector<std::pair<int, double>> pills; // and every how many seconds each is asked
    std::map<std::string, std::vector<int>> hooks; // by event
    std::map<uint64_t, std::vector<int>> functions; // of the rows, by query
    ExtensionTask* running = nullptr;
    LuaWait wait; // set by the function that has just been called and waits
};

// A field of the table on top.
bool booleanField(lua_State* state, const char* name);

struct ExtensionApi {
    // Puts the global "glint" into the extension's state.
    static void install(Extension& extension);
    // Then config.lua can run as an extension too: what sets the launcher does nothing while it runs.
    static void withoutSettings(Extension& extension);
    static int commands(lua_State* state);
    static int keys(lua_State* state);
};

} // namespace launcher
