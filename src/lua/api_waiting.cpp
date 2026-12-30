#include "lua/api.h"

#include "platform/windows_actions.h"
#include "platform/windows_apps.h"
#include "platform/windows_audio.h"
#include "platform/windows_autostart.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_database.h"
#include "platform/windows_desktop.h"
#include "platform/windows_media.h"
#include "platform/windows_program.h"
#include "platform/windows_screen.h"
#include "platform/windows_web.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <format>
#include <mutex>

namespace launcher {
namespace {

// What waits yields, and its results come from the thread that did the work. Not possible while init.lua runs.
bool canWait(lua_State* state) {
    const bool main = lua_pushthread(state);
    lua_pop(state, 1);
    const Extension& extension = extensionOf(state);
    return !main && extension.running && extension.running->thread == state;
}

int waiting(lua_State* state, LuaWait wait) {
    extensionOf(state).wait = std::move(wait);
    return 0;
}

// For what needs the window the owner came from. The panel is only in the way when it stays open.
StepAside stepAside(lua_State* state) {
    const Extension& extension = extensionOf(state);
    return extension.running->stays ? extension.callbacks().aside : StepAside();
}

constexpr size_t shownEntries = 300; // a list has no more rows
constexpr char onlyInHandlers[] = "can only be used in a query or an action";

int wait(lua_State* state) {
    const double seconds = luaL_checknumber(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [seconds](std::stop_token stop, const auto&) -> LuaResults {
        std::mutex mutex;
        std::condition_variable_any wake;
        std::unique_lock lock(mutex);
        wake.wait_for(lock, stop, std::chrono::duration<double>(seconds), [] { return false; });
        return [](lua_State*) { return 0; };
    });
    return lua_yield(state, 0);
}

// By the number of the process: how busy each was in the seconds.
int processUseOf(lua_State* state) {
    const double seconds = std::clamp(luaL_optnumber(state, 1, 0.5), 0.1, 5.0);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [seconds](std::stop_token stop, const auto&) -> LuaResults {
        return [uses = processUse(seconds, stop)](lua_State* state) {
            lua_newtable(state);
            for (const auto& [id, use] : uses) {
                lua_createtable(state, 0, 2);
                lua_pushnumber(state, use.processor);
                lua_setfield(state, -2, "processor");
                lua_pushnumber(state, use.graphics);
                lua_setfield(state, -2, "graphics");
                lua_rawseti(state, -2, static_cast<int>(id));
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int paste(lua_State* state) {
    luaL_optstring(state, 1, "");
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    std::optional<std::string> given;
    if (!lua_isnoneornil(state, 1))
        given = text(state, 1);
    waiting(state, [given = std::move(given), aside = stepAside(state)](std::stop_token stop, const auto&) -> LuaResults {
        return [done = pasteIntoFront(stop, given ? &*given : nullptr, aside)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

WebRequest readRequest(lua_State* state) {
    WebRequest request{.address = text(state, 1)};
    if (!lua_istable(state, 2))
        return request;
    lua_settop(state, 2);
    if (std::string method = stringField(state, "method"); !method.empty())
        request.method = std::move(method);
    request.body = stringField(state, "body");
    lua_pushstring(state, "headers");
    lua_rawget(state, 2);
    if (lua_istable(state, -1)) {
        lua_pushnil(state);
        while (lua_next(state, -2)) {
            if (lua_type(state, -2) == LUA_TSTRING && lua_isstring(state, -1))
                request.headers.emplace_back(lua_tostring(state, -2), lua_tostring(state, -1));
            lua_pop(state, 1);
        }
    }
    return request;
}

int fetch(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [request = readRequest(state)](std::stop_token stop, const auto&) -> LuaResults {
        return [answer = launcher::fetch(request, stop)](lua_State* state) {
            if (!answer.status) {
                lua_pushnil(state);
                push(state, answer.error);
                return 2;
            }
            lua_createtable(state, 0, 3);
            lua_pushnumber(state, answer.status);
            lua_setfield(state, -2, "status");
            lua_pushboolean(state, answer.status >= 200 && answer.status < 300);
            lua_setfield(state, -2, "ok");
            setField(state, "body", answer.body);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// Rows as tables by the names of the columns, or nil and why not.
int database(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state,
        [file = text(state, 1), question = text(state, 2),
            values = lua_istable(state, 3) ? texts(state, 3) : std::vector<std::string>()](
            std::stop_token stop, const auto&) -> LuaResults {
            return [answer = askDatabase(file, question, values, stop)](lua_State* state) {
                if (!answer.error.empty()) {
                    lua_pushnil(state);
                    push(state, answer.error);
                    return 2;
                }
                lua_createtable(state, static_cast<int>(answer.rows.size()), 0);
                for (size_t i = 0; i < answer.rows.size(); ++i) {
                    lua_createtable(state, 0, static_cast<int>(answer.columns.size()));
                    for (size_t j = 0; j < answer.columns.size(); ++j) {
                        push(state, answer.columns[j]);
                        if (const auto number = std::get_if<double>(&answer.rows[i][j]))
                            lua_pushnumber(state, *number);
                        else if (const auto words = std::get_if<std::string>(&answer.rows[i][j]))
                            push(state, *words);
                        else
                            lua_pushnil(state);
                        lua_rawset(state, -3);
                    }
                    lua_rawseti(state, -2, static_cast<int>(i) + 1);
                }
                return 1;
            };
        });
    return lua_yield(state, 0);
}

ProgramCall readCall(lua_State* state) {
    ProgramCall call;
    lua_settop(state, 1);
    call.program = stringField(state, "program");
    call.input = stringField(state, "input");
    call.folder = stringField(state, "folder");
    call.terminal = booleanField(state, "terminal");
    lua_pushstring(state, "arguments");
    lua_rawget(state, 1);
    if (lua_istable(state, -1)) {
        call.arguments = texts(state, lua_gettop(state));
    }
    lua_pushstring(state, "line");
    lua_rawget(state, 1);
    if (lua_isfunction(state, -1))
        extensionOf(state).running->lineFunction = luaL_ref(state, LUA_REGISTRYINDEX);
    return call;
}

int execute(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    ProgramCall call = readCall(state);
    const bool lines = extensionOf(state).running->lineFunction != 0;
    waiting(state, [call = std::move(call), lines](std::stop_token stop, const auto& line) -> LuaResults {
        const ProgramResult result = runForOutput(call, stop, lines ? line : std::function<void(std::string)>());
        return [result](lua_State* state) {
            if (!result.started) {
                lua_pushnil(state);
                push(state, result.errors);
                return 2;
            }
            lua_createtable(state, 0, 3);
            lua_pushnumber(state, result.code);
            lua_setfield(state, -2, "code");
            setField(state, "output", result.output);
            setField(state, "errors", result.errors);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

void pushFiles(lua_State* state, const std::vector<FoundFile>& files) {
    lua_createtable(state, static_cast<int>(files.size()), 0);
    int position = 0;
    for (const FoundFile& file : files) {
        lua_createtable(state, 0, 4);
        setField(state, "path", file.path);
        lua_pushboolean(state, file.folder);
        lua_setfield(state, -2, "folder");
        lua_pushnumber(state, static_cast<double>(file.size));
        lua_setfield(state, -2, "size");
        lua_pushnumber(state, static_cast<double>(file.time));
        lua_setfield(state, -2, "time");
        lua_rawseti(state, -2, ++position);
    }
}

int findFiles(lua_State* state) {
    luaL_checkstring(state, 1);
    const double count = luaL_optnumber(state, 2, 50);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    std::vector<std::string> folders;
    if (lua_istable(state, 3))
        folders = texts(state, 3);
    constexpr const char* kinds[] = {"all", "files", "folders", nullptr};
    const auto kind = static_cast<FileKind>(luaL_checkoption(state, 4, "all", kinds));
    waiting(state,
        [&files = extensionOf(state).files(), used = extensionOf(state).usedFiles(), wanted = text(state, 1), folders = std::move(folders), kind,
            count = static_cast<size_t>(std::clamp(count, 1.0, 1000.0))](
            std::stop_token stop, const auto&) -> LuaResults {
            return [found = files.find(wanted, folders, count, stop, used, kind)](lua_State* state) {
                pushFiles(state, found);
                return 1;
            };
        });
    return lua_yield(state, 0);
}

// By path, what lies in each folder and all below it.
int folderSizesOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [folders = texts(state, 1)](std::stop_token stop, const auto&) -> LuaResults {
        return [folders, sizes = folderSizes(folders, stop)](lua_State* state) {
            lua_createtable(state, 0, static_cast<int>(folders.size()));
            for (size_t i = 0; i < folders.size(); ++i) {
                push(state, folders[i]);
                lua_pushnumber(state, static_cast<double>(sizes[i]));
                lua_rawset(state, -3);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int appsOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token stop, const auto&) -> LuaResults {
        return [all = installedApps(stop)](lua_State* state) {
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
        };
    });
    return lua_yield(state, 0);
}

int startupEntriesOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token stop, const auto&) -> LuaResults {
        return [all = startupEntries(stop)](lua_State* state) {
            constexpr const char* kinds[] = {"registry", "once", "policy", "folder", "task", "package"};
            const auto flag = [state](const char* name, bool value) {
                lua_pushboolean(state, value);
                lua_setfield(state, -2, name);
            };
            const auto number = [state](const char* name, double value) {
                lua_pushnumber(state, value);
                lua_setfield(state, -2, name);
            };
            lua_createtable(state, static_cast<int>(all.size()), 0);
            int position = 0;
            for (const StartupEntry& entry : all) {
                lua_createtable(state, 0, 20);
                setField(state, "kind", kinds[static_cast<size_t>(entry.kind)]);
                setField(state, "name", entry.name);
                setField(state, "place", entry.place);
                setField(state, "command", entry.command);
                setField(state, "program", entry.program);
                setField(state, "icon", entry.icon);
                setField(state, "stateKey", entry.stateKey);
                setField(state, "stateValue", entry.stateValue);
                setField(state, "description", entry.description);
                setField(state, "publisher", entry.publisher);
                setField(state, "version", entry.version);
                setField(state, "trigger", entry.trigger);
                flag("everyone", entry.everyone);
                flag("on", entry.on);
                flag("missing", entry.missing);
                flag("elevated", entry.elevated);
                number("since", static_cast<double>(entry.since));
                number("lastRun", static_cast<double>(entry.lastRun));
                number("lastResult", entry.lastResult);
                lua_rawseti(state, -2, ++position);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// Gives nothing when it cannot be read.
int clipboardHistoryOf(lua_State* state) {
    luaL_optstring(state, 1, "");
    constexpr const char* kinds[] = {"text", "pictures", "files", "all", nullptr};
    constexpr ClipKind each[] = {ClipKind::text, ClipKind::picture, ClipKind::files};
    const auto chosen = static_cast<size_t>(luaL_checkoption(state, 2, "all", kinds));
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state,
        [history = extensionOf(state).clipboard(), wanted = lua_isnoneornil(state, 1) ? std::string() : text(state, 1),
            kind = chosen < std::size(each) ? std::optional(each[chosen]) : std::nullopt](
            std::stop_token, const auto&) -> LuaResults {
            return [found = history ? history->find(wanted, shownEntries, kind) : std::nullopt](lua_State* state) {
                if (!found)
                    return 0;
                lua_createtable(state, static_cast<int>(found->size()), 0);
                int position = 0;
                for (const ClipboardHistory::Entry& entry : *found) {
                    lua_createtable(state, 0, 5);
                    setField(state, "id", std::to_string(entry.id));
                    setField(state, "text", entry.text);
                    if (!entry.picture.empty())
                        setField(state, "image", entry.picture);
                    if (int width = 0, height = 0; !entry.picture.empty() && sscanf_s(entry.text.c_str(), "%d × %d", &width, &height) == 2) {
                        lua_pushnumber(state, width);
                        lua_setfield(state, -2, "width");
                        lua_pushnumber(state, height);
                        lua_setfield(state, -2, "height");
                    }
                    if (!entry.files.empty()) {
                        lua_createtable(state, static_cast<int>(entry.files.size()), 0);
                        int file = 0;
                        for (const std::string& path : entry.files) {
                            push(state, path);
                            lua_rawseti(state, -2, ++file);
                        }
                        lua_setfield(state, -2, "files");
                    }
                    lua_pushboolean(state, entry.pinned);
                    lua_setfield(state, -2, "pinned");
                    lua_pushnumber(state, static_cast<double>(entry.time));
                    lua_setfield(state, -2, "time");
                    lua_rawseti(state, -2, ++position);
                }
                return 1;
            };
        });
    return lua_yield(state, 0);
}

// Waits, because files can be on a drive that sleeps.
int restoreClipboard(lua_State* state) {
    const uint64_t id = std::strtoull(luaL_checkstring(state, 1), nullptr, 10);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [history = extensionOf(state).clipboard(), id](std::stop_token, const auto&) -> LuaResults {
        using enum ClipboardHistory::Copied;
        return [copied = history ? history->copy(id) : no](lua_State* state) {
            lua_pushboolean(state, copied == yes);
            if (copied != missing)
                return 1;
            push(state, "missing");
            return 2;
        };
    });
    return lua_yield(state, 0);
}

// For pictures that are only looked at.
std::string temporaryFolder(const char* name) {
    std::error_code error;
    return toUtf8Text(std::filesystem::temp_directory_path(error) / name);
}

int mediaOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token, const auto&) -> LuaResults {
        return [sessions = mediaSessions(temporaryFolder("launcher-media"))](lua_State* state) {
            lua_createtable(state, static_cast<int>(sessions.size()), 0);
            int position = 0;
            for (const MediaSession& session : sessions) {
                lua_createtable(state, 0, 9);
                setField(state, "app", session.app);
                setField(state, "title", session.title);
                setField(state, "artist", session.artist);
                setField(state, "album", session.album);
                if (!session.picture.empty())
                    setField(state, "picture", session.picture);
                lua_pushboolean(state, session.playing);
                lua_setfield(state, -2, "playing");
                lua_pushboolean(state, session.current);
                lua_setfield(state, -2, "current");
                lua_pushnumber(state, session.position);
                lua_setfield(state, -2, "position");
                lua_pushnumber(state, session.duration);
                lua_setfield(state, -2, "duration");
                if (session.told) {
                    lua_pushnumber(state, std::chrono::duration<double>(session.told->time_since_epoch()).count());
                    lua_setfield(state, -2, "told");
                }
                lua_rawseti(state, -2, ++position);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int controlMediaOf(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_checkstring(state, 2);
    const double value = luaL_optnumber(state, 3, 0);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [app = text(state, 1), action = text(state, 2), value](std::stop_token, const auto&) -> LuaResults {
        return [done = controlMedia(app, action, value)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int openPlayerOf(lua_State* state) {
    luaL_checkstring(state, 1);
    luaL_optstring(state, 2, "");
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [app = text(state, 1), title = lua_isnoneornil(state, 2) ? "" : text(state, 2)](std::stop_token, const auto&) -> LuaResults {
        return [done = openPlayer(app, title)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int audioOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [](std::stop_token, const auto&) -> LuaResults {
        return [sessions = audioSessions()](lua_State* state) {
            lua_createtable(state, static_cast<int>(sessions.size()), 0);
            int position = 0;
            for (const AudioSession& session : sessions) {
                lua_createtable(state, 0, 9);
                setField(state, "id", session.id);
                setField(state, "path", session.path);
                setField(state, "name", session.name);
                setField(state, "device", session.device);
                lua_pushnumber(state, session.process);
                lua_setfield(state, -2, "process");
                lua_pushnumber(state, session.volume);
                lua_setfield(state, -2, "volume");
                for (const auto& [name, value] :
                    {std::pair("muted", session.muted), std::pair("active", session.active), std::pair("system", session.system)}) {
                    lua_pushboolean(state, value);
                    lua_setfield(state, -2, name);
                }
                lua_rawseti(state, -2, ++position);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int setAudioOf(lua_State* state) {
    luaL_checktype(state, 1, LUA_TTABLE);
    luaL_checktype(state, 2, LUA_TTABLE);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    std::optional<double> volume;
    std::optional<bool> muted;
    lua_getfield(state, 2, "volume");
    if (lua_isnumber(state, -1))
        volume = lua_tonumber(state, -1);
    lua_getfield(state, 2, "muted");
    if (lua_isboolean(state, -1))
        muted = lua_toboolean(state, -1);
    waiting(state, [ids = texts(state, 1), volume, muted](std::stop_token, const auto&) -> LuaResults {
        return [done = setAudio(ids, volume, muted)](lua_State* state) {
            lua_pushboolean(state, done);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

// Waits for work that gives a text or nothing.
int waitForText(lua_State* state, std::function<std::optional<std::string>(std::stop_token)> work) {
    waiting(state, [work = std::move(work)](std::stop_token stop, const auto&) -> LuaResults {
        return [found = work(stop)](lua_State* state) {
            if (found)
                push(state, *found);
            else
                lua_pushnil(state);
            return 1;
        };
    });
    return lua_yield(state, 0);
}

int pickColorOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, pickColor);
}

int captureRegionOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(
        state, [](std::stop_token stop) { return captureRegion(temporaryFolder("launcher-screen"), stop); });
}

int clipboardPictureOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [](std::stop_token) { return clipboardPicture(temporaryFolder("launcher-screen")); });
}

int textInPictureOf(lua_State* state) {
    luaL_checkstring(state, 1);
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [file = text(state, 1)](std::stop_token) { return textInPicture(file); });
}

int selectedTextOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    return waitForText(state, [aside = stepAside(state)](std::stop_token stop) -> std::optional<std::string> {
        std::string found = selectedText(stop, aside);
        return found.empty() ? std::nullopt : std::optional(std::move(found));
    });
}

int selectedFilesOf(lua_State* state) {
    if (!canWait(state))
        return luaL_error(state, onlyInHandlers);
    waiting(state, [aside = stepAside(state)](std::stop_token stop, const auto&) -> LuaResults {
        return [files = selectedFiles(stop, aside)](lua_State* state) {
            lua_createtable(state, static_cast<int>(files.size()), 0);
            for (int i = 0; const std::string& file : files) {
                push(state, file);
                lua_rawseti(state, -2, ++i);
            }
            return 1;
        };
    });
    return lua_yield(state, 0);
}

constexpr ApiFunction functions[] = {
    {"paste", paste}, {"wait", wait}, {"fetch", fetch}, {"database", database}, {"execute", execute},
    {"findFiles", findFiles}, {"folderSizes", folderSizesOf}, {"apps", appsOf}, {"startupEntries", startupEntriesOf}, {"clipboardHistory", clipboardHistoryOf}, {"restoreClipboard", restoreClipboard}, {"media", mediaOf},
    {"controlMedia", controlMediaOf}, {"openPlayer", openPlayerOf}, {"pickColor", pickColorOf}, {"captureRegion", captureRegionOf},
    {"clipboardPicture", clipboardPictureOf}, {"textInPicture", textInPictureOf}, {"selectedText", selectedTextOf},
    {"selectedFiles", selectedFilesOf}, {"processUse", processUseOf}, {"audio", audioOf}, {"setAudio", setAudioOf}};

} // namespace

std::span<const ApiFunction> waitingFunctions() { return functions; }

} // namespace launcher
