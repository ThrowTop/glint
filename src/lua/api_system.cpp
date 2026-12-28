#include "lua/api.h"

#include "core/emoji_font.h"
#include "core/store.h"
#include "platform/windows_actions.h"
#include "platform/windows_apps.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_desktop.h"
#include "platform/windows_folders.h"
#include "platform/windows_program.h"

#include <algorithm>
#include <cstdlib>
#include <optional>

namespace launcher {
namespace {

int open(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, openItem(text(state, 1), OpenMode::normal));
    return 1;
}

int run(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!lua_istable(state, 2))
        luaL_optstring(state, 2, "");
    const bool hidden = lua_toboolean(state, 3);
    const std::string arguments = lua_istable(state, 2) ? commandLine(texts(state, 2)) : text(state, 2);
    lua_pushboolean(state, runProgram(text(state, 1), arguments, hidden));
    return 1;
}

// The whole file, or nil and why not: "missing" when there is none.
int readWhole(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::filesystem::path file = pathOf(text(state, 1));
    if (const auto content = readFile(file)) {
        push(state, *content);
        return 1;
    }
    std::error_code error;
    const bool missing = !std::filesystem::exists(file, error) && !error;
    lua_pushnil(state);
    push(state, missing ? "missing" : "it cannot be opened");
    return 2;
}

int writeWhole(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    lua_pushboolean(state, replaceFile(pathOf(text(state, 1)), text(state, 2)));
    return 1;
}

int showFile(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, showInFolder(text(state, 1)));
    return 1;
}

int copy(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, copyText(text(state, 1)));
    return 1;
}

int clipboard(lua_State* state) {
    push(state, clipboardText());
    return 1;
}

int processes(lua_State* state) {
    const std::vector<Process> running = runningProcesses();
    lua_createtable(state, static_cast<int>(running.size()), 0);
    int position = 0;
    for (const Process& process : running) {
        lua_createtable(state, 0, 4);
        lua_pushnumber(state, process.id);
        lua_setfield(state, -2, "id");
        setField(state, "name", process.name);
        setField(state, "path", process.path);
        if (process.known) {
            lua_pushnumber(state, static_cast<double>(process.memory));
            lua_setfield(state, -2, "memory");
        }
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int hasProgramOf(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, hasProgram(text(state, 1)));
    return 1;
}

int endProcess(lua_State* state) {
    const auto id = static_cast<uint32_t>(luaL_checknumber(state, 1));
    const char* const name = luaL_checkstring(state, 2);
    lua_pushboolean(state, launcher::endProcess(id, name));
    return 1;
}

int apps(lua_State* state) {
    const std::vector<InstalledApp> all = installedApps();
    lua_createtable(state, static_cast<int>(all.size()), 0);
    int position = 0;
    for (const InstalledApp& app : all) {
        lua_createtable(state, 0, 9);
        setField(state, "id", app.id);
        setField(state, "title", app.title);
        setField(state, "version", app.version);
        setField(state, "publisher", app.publisher);
        setField(state, "folder", app.folder);
        setField(state, "icon", app.icon);
        setField(state, "command", app.command);
        lua_pushnumber(state, static_cast<double>(app.size));
        lua_setfield(state, -2, "size");
        lua_pushnumber(state, static_cast<double>(app.time));
        lua_setfield(state, -2, "time");
        lua_pushboolean(state, app.package);
        lua_setfield(state, -2, "package");
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int uninstall(lua_State* state) {
    lua_pushboolean(state, uninstallApp(luaL_checkstring(state, 1)));
    return 1;
}

int windows(lua_State* state) {
    const std::vector<OpenWindow> open = openWindows();
    lua_createtable(state, static_cast<int>(open.size()), 0);
    int position = 0;
    for (const OpenWindow& window : open) {
        lua_createtable(state, 0, 4);
        lua_pushnumber(state, static_cast<double>(window.id));
        lua_setfield(state, -2, "id");
        setField(state, "title", window.title);
        setField(state, "program", window.program);
        lua_pushboolean(state, window.minimized);
        lua_setfield(state, -2, "minimized");
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int showWindow(lua_State* state) {
    lua_pushboolean(state, launcher::showWindow(static_cast<uint64_t>(luaL_checknumber(state, 1))));
    return 1;
}

int closeWindow(lua_State* state) {
    lua_pushboolean(state, launcher::closeWindow(static_cast<uint64_t>(luaL_checknumber(state, 1))));
    return 1;
}

int userFolder(lua_State* state) {
    const std::string folder = knownFolder(luaL_checkstring(state, 1));
    if (folder.empty())
        lua_pushnil(state);
    else
        push(state, folder);
    return 1;
}

void pushEntry(lua_State* state, const std::filesystem::directory_entry& entry) {
    lua_createtable(state, 0, 5);
    setField(state, "name", toUtf8Text(entry.path().filename()));
    setField(state, "path", toUtf8Text(entry.path()));
    std::error_code ignored;
    const bool isFolder = entry.is_directory(ignored);
    lua_pushboolean(state, isFolder);
    lua_setfield(state, -2, "folder");
    const uintmax_t size = isFolder ? 0 : entry.file_size(ignored);
    lua_pushnumber(state, ignored ? 0 : static_cast<double>(size));
    lua_setfield(state, -2, "size");
    const auto changed = entry.last_write_time(ignored);
    // Of what is gone already or may not be asked.
    const auto time = ignored ? std::chrono::system_clock::time_point()
                              : std::chrono::clock_cast<std::chrono::system_clock>(changed);
    lua_pushnumber(state, static_cast<double>(std::chrono::system_clock::to_time_t(time)));
    lua_setfield(state, -2, "time");
}

int info(lua_State* state) {
    luaL_checkstring(state, 1);
    std::error_code error;
    const std::filesystem::directory_entry entry(pathOf(text(state, 1)), error);
    if (error || !entry.exists(error))
        return 0;
    pushEntry(state, entry);
    return 1;
}

int makeFolder(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::filesystem::path folder = pathOf(text(state, 1));
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    lua_pushboolean(state, std::filesystem::is_directory(folder, error));
    return 1;
}

// The files and folders in a folder, or nothing when it cannot be read.
int list(lua_State* state) {
    luaL_checkstring(state, 1);
    const std::string folder = text(state, 1);
    std::error_code error;
    std::filesystem::directory_iterator entries(
        std::u8string(folder.begin(), folder.end()), std::filesystem::directory_options::skip_permission_denied, error);
    if (error)
        return 0;
    lua_newtable(state);
    int position = 0;
    for (; entries != std::filesystem::directory_iterator() && position < 20000; entries.increment(error)) {
        if (error)
            break;
        pushEntry(state, *entries);
        lua_rawseti(state, -2, ++position);
    }
    return 1;
}

int recycleOf(lua_State* state) {
    luaL_checkstring(state, 1);
    lua_pushboolean(state, recycle(text(state, 1)));
    return 1;
}

int move(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    lua_pushboolean(state, moveFile(text(state, 1), text(state, 2)));
    return 1;
}

int copyFilesOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    lua_pushboolean(state, copyFiles(texts(state, 1)));
    return 1;
}

int copyPictureOf(lua_State* state) {
    lua_pushboolean(state, copyPicture(luaL_checkstring(state, 1)));
    return 1;
}

// The number of an entry of the clipboard history, as clipboardHistory gives it.
uint64_t entryId(lua_State* state) { return std::strtoull(luaL_checkstring(state, 1), nullptr, 10); }

int deleteClipboard(lua_State* state) {
    const uint64_t id = entryId(state);
    const auto& history = extensionOf(state).clipboard();
    lua_pushboolean(state, history && history->remove(id));
    return 1;
}

int pinClipboard(lua_State* state) {
    const uint64_t id = entryId(state);
    const auto& history = extensionOf(state).clipboard();
    lua_pushboolean(state, history && history->pin(id, lua_toboolean(state, 2)));
    return 1;
}

int clearClipboard(lua_State* state) {
    const auto& history = extensionOf(state).clipboard();
    lua_pushboolean(state, history && history->clear());
    return 1;
}

int recordClipboardOf(lua_State* state) {
    const double count = luaL_checknumber(state, 1), megabytes = luaL_checknumber(state, 2);
    extensionOf(state).recordClipboard({.count = static_cast<size_t>(std::clamp(count, 1.0, 5000.0)),
        .bytes = static_cast<uint64_t>(std::clamp(megabytes, 1.0, 10000.0) * 1024 * 1024)});
    return 0;
}

int emojiCharacters(lua_State* state) {
    lua_newtable(state);
    const std::string chosen = extensionOf(state).host.launcherSettings()["emojiFont"];
    int count = 0;
    for (const std::filesystem::path& file : {pathOf(chosen), windowsEmojiFont()}) {
        if (file.empty())
            continue;
        const EmojiFont font = readEmojiFont(file);
        for (const auto& [first, last] : font.characters) {
            lua_createtable(state, 2, 0);
            lua_pushnumber(state, first);
            lua_rawseti(state, -2, 1);
            lua_pushnumber(state, last);
            lua_rawseti(state, -2, 2);
            lua_rawseti(state, -2, ++count);
        }
    }
    return 1;
}

constexpr ApiFunction functions[] = {
    {"emojiCharacters", emojiCharacters},
    {"open", open}, {"run", run}, {"readFile", readWhole}, {"writeFile", writeWhole}, {"showFile", showFile},
    {"copy", copy}, {"clipboard", clipboard}, {"processes", processes}, {"hasProgram", hasProgramOf}, {"endProcess", endProcess}, {"apps", apps},
    {"uninstall", uninstall}, {"windows", windows}, {"showWindow", showWindow}, {"closeWindow", closeWindow},
    {"userFolder", userFolder}, {"list", list},
    {"deleteClipboard", deleteClipboard}, {"pinClipboard", pinClipboard}, {"clearClipboard", clearClipboard},
    {"recordClipboard", recordClipboardOf}, {"copyFiles", copyFilesOf}, {"copyPicture", copyPictureOf},
    {"recycle", recycleOf}, {"move", move}, {"info", info}, {"makeFolder", makeFolder}};

} // namespace

std::span<const ApiFunction> systemFunctions() { return functions; }

} // namespace launcher
