#include "lua/flow_import.h"

#include "core/store.h"
#include "lua/json.h"
#include "lua/state.h"

#include <algorithm>
#include <optional>

namespace launcher {
namespace {

constexpr std::string_view programPlugin = "791FC278BA414111B8D1886DFE447410";

// Leaves the table of a file on the stack.
bool read(lua_State* state, const std::filesystem::path& file) {
    const std::optional<std::string> content = readFile(file);
    if (!content)
        return false;
    std::string_view text = *content;
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    if (!pushJson(state, text))
        return false;
    if (lua_istable(state, -1))
        return true;
    lua_pop(state, 1);
    return false;
}

// Calls the function with each table of the list on the top of the stack.
template <class Function> void each(lua_State* state, Function function) {
    if (!lua_istable(state, -1))
        return;
    for (size_t i = 1; i <= lua_objlen(state, -1); ++i) {
        lua_rawgeti(state, -1, static_cast<int>(i));
        if (lua_istable(state, -1))
            function();
        lua_pop(state, 1);
    }
}

} // namespace

FlowSettings readFlow(const std::filesystem::path& folder) {
    FlowSettings result;
    LuaState lua(folder, [](std::string) {});
    lua_State* const state = lua.get();
    if (read(state, folder / "Settings.json")) {
        result.font = stringField(state, "QueryBoxFont");
        lua_getfield(state, -1, "CustomShortcuts");
        std::vector<Alias> all;
        each(state, [&] {
            std::string target = stringField(state, "Value");
            if (target.starts_with("url "))
                target.erase(0, 4);
            if (std::string text = stringField(state, "Key"); !text.empty() && !target.empty())
                all.push_back({std::move(text), std::move(target), ""});
        });
        // Flow needs one for every beginning of a word; here an alias matches while it is typed.
        for (const Alias& alias : all) {
            if (std::ranges::none_of(all, [&](const Alias& other) {
                    return other.target == alias.target && other.text.size() > alias.text.size() &&
                           other.text.starts_with(alias.text);
                }))
                result.aliases.push_back(alias);
        }
        lua_settop(state, 0);
    }
    if (read(state, folder / "MultipleTopMostRecord.json")) {
        lua_getfield(state, -1, "records");
        if (lua_istable(state, -1)) {
            lua_pushnil(state);
            while (lua_next(state, -2)) {
                if (lua_type(state, -2) == LUA_TSTRING) {
                    const std::string query = lua_tostring(state, -2);
                    each(state, [&] {
                        if (stringField(state, "PluginID") == programPlugin)
                            result.pins.emplace_back(query, stringField(state, "Title"));
                    });
                }
                lua_pop(state, 1);
            }
        }
    }
    return result;
}

} // namespace launcher
