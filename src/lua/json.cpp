#include "lua/json.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>

namespace launcher {
namespace {

constexpr int deepest = 100;

// How far a string goes before its end or something to replace.
size_t plainLength(std::string_view text) {
    size_t i = 0;
    while (i < text.size() && text[i] != '"' && text[i] != '\\')
        ++i;
    return i;
}

struct Reader {
    lua_State* state;
    std::string_view rest;

    int null = 0; // where on the stack the value for null is; nil without one

    void skip() {
        size_t i = 0;
        while (i < rest.size() && (rest[i] == ' ' || rest[i] == '\n' || rest[i] == '\r' || rest[i] == '\t'))
            ++i;
        rest.remove_prefix(i);
    }

    bool take(char c) {
        skip();
        if (!rest.starts_with(c))
            return false;
        rest.remove_prefix(1);
        return true;
    }

    bool word(std::string_view text) {
        if (!rest.starts_with(text))
            return false;
        rest.remove_prefix(text.size());
        return true;
    }

    // Four hexadecimal digits.
    bool unit(uint32_t& code) {
        if (rest.size() < 4)
            return false;
        const auto [end, error] = std::from_chars(rest.data(), rest.data() + 4, code, 16);
        if (error != std::errc() || end != rest.data() + 4)
            return false;
        rest.remove_prefix(4);
        return true;
    }

    static void append(std::string& text, uint32_t code) {
        if (code < 0x80) {
            text += static_cast<char>(code);
        } else if (code < 0x800) {
            text += static_cast<char>(0xC0 | code >> 6);
            text += static_cast<char>(0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            text += static_cast<char>(0xE0 | code >> 12);
            text += static_cast<char>(0x80 | (code >> 6 & 0x3F));
            text += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            text += static_cast<char>(0xF0 | code >> 18);
            text += static_cast<char>(0x80 | (code >> 12 & 0x3F));
            text += static_cast<char>(0x80 | (code >> 6 & 0x3F));
            text += static_cast<char>(0x80 | (code & 0x3F));
        }
    }

    // What follows the opening quotation mark.
    bool string(std::string& text) {
        while (!rest.empty()) {
            const size_t plain = plainLength(rest);
            text.append(rest.substr(0, plain));
            rest.remove_prefix(plain);
            if (rest.empty())
                return false;
            const char c = rest.front();
            rest.remove_prefix(1);
            if (c == '"')
                return true;
            if (rest.empty())
                return false;
            const char escape = rest.front();
            rest.remove_prefix(1);
            switch (escape) {
            case 'n': text += '\n'; break;
            case 't': text += '\t'; break;
            case 'r': text += '\r'; break;
            case 'b': text += '\b'; break;
            case 'f': text += '\f'; break;
            case 'u': {
                uint32_t code = 0;
                if (!unit(code))
                    return false;
                uint32_t low = 0;
                if (code >= 0xD800 && code < 0xDC00 && word("\\u")) {
                    if (!unit(low))
                        return false;
                    code = 0x10000 + ((code - 0xD800) << 10) + ((low - 0xDC00) & 0x3FF);
                }
                append(text, code);
                break;
            }
            default: text += escape;
            }
        }
        return false;
    }

    // Most strings have nothing to replace and go to Lua from where they are.
    bool pushString() {
        if (!take('"'))
            return false;
        if (const size_t plain = plainLength(rest); plain < rest.size() && rest[plain] == '"') {
            lua_pushlstring(state, rest.data(), plain);
            rest.remove_prefix(plain + 1);
            return true;
        }
        std::string text;
        if (!string(text))
            return false;
        lua_pushlstring(state, text.data(), text.size());
        return true;
    }

    // Leaves one value on the stack when true, and possibly some when false.
    bool value(int depth) {
        if (depth > deepest || !lua_checkstack(state, 4))
            return false;
        skip();
        if (rest.empty())
            return false;
        if (rest.front() == '"')
            return pushString();
        if (take('{')) {
            lua_newtable(state);
            if (take('}'))
                return true;
            do {
                if (!pushString() || !take(':') || !value(depth + 1))
                    return false;
                lua_rawset(state, -3);
            } while (take(','));
            return take('}');
        }
        if (take('[')) {
            lua_newtable(state);
            if (take(']'))
                return true;
            int position = 0;
            do {
                if (!value(depth + 1))
                    return false;
                lua_rawseti(state, -2, ++position);
            } while (take(','));
            return take(']');
        }
        if (word("true") || word("false")) {
            lua_pushboolean(state, rest.data()[-2] == 'u');
            return true;
        }
        if (word("null")) {
            if (null)
                lua_pushvalue(state, null);
            else
                lua_pushnil(state);
            return true;
        }
        double number = 0;
        const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), number);
        if (error != std::errc())
            return false;
        rest.remove_prefix(static_cast<size_t>(end - rest.data()));
        lua_pushnumber(state, number);
        return true;
    }
};

void writeString(std::string& out, std::string_view text) {
    out += '"';
    size_t from = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (static_cast<unsigned char>(c) >= 0x20 && c != '"' && c != '\\')
            continue;
        out.append(text.substr(from, i - from));
        from = i + 1;
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += std::format("\\u{:04x}", static_cast<int>(c));
        }
    }
    out.append(text.substr(from));
    out += '"';
}

void newLine(std::string& out, std::string_view indent, int depth) {
    if (indent.empty())
        return;
    out += '\n';
    for (int i = 0; i < depth; ++i)
        out += indent;
}

void write(lua_State* state, std::string& out, std::string_view indent, int depth) {
    switch (lua_type(state, -1)) {
    case LUA_TBOOLEAN: out += lua_toboolean(state, -1) ? "true" : "false"; return;
    case LUA_TNUMBER: {
        const double number = lua_tonumber(state, -1);
        char text[32];
        if (std::isfinite(number))
            out.append(text, std::to_chars(text, text + sizeof text, number).ptr);
        else
            out += "null";
        return;
    }
    case LUA_TSTRING: {
        size_t length = 0;
        const char* const text = lua_tolstring(state, -1, &length);
        writeString(out, {text, length});
        return;
    }
    case LUA_TTABLE: break;
    default: out += "null"; return;
    }
    if (depth > deepest || !lua_checkstack(state, 4)) {
        out += "null";
        return;
    }
    const size_t length = lua_objlen(state, -1);
    lua_pushnil(state);
    const bool empty = !lua_next(state, -2);
    if (!empty)
        lua_pop(state, 2);
    if (length || empty) {
        out += '[';
        for (size_t i = 1; i <= length; ++i) {
            out += i > 1 ? "," : "";
            newLine(out, indent, depth + 1);
            lua_rawgeti(state, -1, static_cast<int>(i));
            write(state, out, indent, depth + 1);
            lua_pop(state, 1);
        }
        if (length)
            newLine(out, indent, depth);
        out += ']';
        return;
    }
    out += '{';
    bool first = true;
    lua_pushnil(state);
    while (lua_next(state, -2)) {
        // A copy of the name, because reading a number as text changes it where it is, which confuses lua_next.
        lua_pushvalue(state, -2);
        if (const char* const name = lua_tostring(state, -1)) {
            out += first ? "" : ",";
            first = false;
            newLine(out, indent, depth + 1);
            writeString(out, name);
            out += indent.empty() ? ":" : ": ";
            lua_pop(state, 1);
            write(state, out, indent, depth + 1);
            lua_pop(state, 1);
        } else {
            lua_pop(state, 2);
        }
    }
    if (!first)
        newLine(out, indent, depth);
    out += '}';
}

int decode(lua_State* state) {
    size_t length = 0;
    const char* const text = luaL_checklstring(state, 1, &length);
    lua_settop(state, 2);
    size_t failed = 0;
    if (pushJson(state, {text, length}, lua_isnil(state, 2) ? 0 : 2, &failed))
        return 1;
    lua_pushnil(state);
    lua_pushfstring(state, "no JSON at character %d", static_cast<int>(failed) + 1);
    return 2;
}

int encode(lua_State* state) {
    luaL_checkany(state, 1);
    const char* const indent = lua_type(state, 2) == LUA_TNUMBER ? "" : luaL_optstring(state, 2, "");
    const int spaces = lua_type(state, 2) == LUA_TNUMBER ? static_cast<int>(lua_tointeger(state, 2)) : 0;
    luaL_argcheck(state, spaces >= 0 && spaces <= 16, 2, "has to be 0 to 16 spaces or a text");
    const std::string text = toJson(state, 1, spaces ? std::string(static_cast<size_t>(spaces), ' ') : indent);
    lua_pushlstring(state, text.data(), text.size());
    return 1;
}

} // namespace

bool pushJson(lua_State* state, std::string_view text, int null, size_t* failed) {
    const int top = lua_gettop(state);
    Reader reader{state, text, null};
    const bool good = reader.value(0);
    reader.skip();
    if (good && reader.rest.empty())
        return true;
    lua_settop(state, top);
    if (failed)
        *failed = text.size() - reader.rest.size();
    return false;
}

std::string toJson(lua_State* state, int index, std::string_view indent) {
    std::string out;
    lua_pushvalue(state, index);
    write(state, out, indent, 0);
    lua_pop(state, 1);
    return out;
}

int openJson(lua_State* state) {
    lua_createtable(state, 0, 3);
    lua_pushcfunction(state, decode);
    lua_setfield(state, -2, "decode");
    lua_pushcfunction(state, encode);
    lua_setfield(state, -2, "encode");
    lua_pushlightuserdata(state, nullptr);
    lua_setfield(state, -2, "null");
    return 1;
}

} // namespace launcher
