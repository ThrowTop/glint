#include "lua/json.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>

namespace launcher {
namespace {

constexpr int deepest = 100;

struct Reader {
    lua_State* state;
    std::string_view rest;

    void skip() { rest.remove_prefix(std::min(rest.find_first_not_of(" \t\r\n"), rest.size())); }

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

    bool string(std::string& text) {
        if (!take('"'))
            return false;
        while (!rest.empty()) {
            const char c = rest.front();
            rest.remove_prefix(1);
            if (c == '"')
                return true;
            if (c != '\\') {
                text += c;
                continue;
            }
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

    // Leaves one value on the stack when true, and possibly some when false.
    bool value(int depth) {
        if (depth > deepest || !lua_checkstack(state, 4))
            return false;
        skip();
        if (rest.empty())
            return false;
        if (rest.front() == '"') {
            std::string text;
            if (!string(text))
                return false;
            lua_pushlstring(state, text.data(), text.size());
            return true;
        }
        if (take('{')) {
            lua_newtable(state);
            if (take('}'))
                return true;
            do {
                std::string name;
                skip();
                if (!string(name) || !take(':'))
                    return false;
                lua_pushlstring(state, name.data(), name.size());
                if (!value(depth + 1))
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
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20)
                out += std::format("\\u{:04x}", static_cast<int>(c));
            else
                out += c;
        }
    }
    out += '"';
}

void write(lua_State* state, std::string& out, int depth) {
    switch (lua_type(state, -1)) {
    case LUA_TBOOLEAN: out += lua_toboolean(state, -1) ? "true" : "false"; return;
    case LUA_TNUMBER: {
        const double number = lua_tonumber(state, -1);
        out += std::isfinite(number) ? std::format("{}", number) : "null";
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
            lua_rawgeti(state, -1, static_cast<int>(i));
            write(state, out, depth + 1);
            lua_pop(state, 1);
        }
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
            writeString(out, name);
            out += ':';
            lua_pop(state, 1);
            write(state, out, depth + 1);
            lua_pop(state, 1);
        } else {
            lua_pop(state, 2);
        }
    }
    out += '}';
}

} // namespace

bool pushJson(lua_State* state, std::string_view text) {
    const int top = lua_gettop(state);
    Reader reader{state, text};
    const bool good = reader.value(0);
    reader.skip();
    if (good && reader.rest.empty())
        return true;
    lua_settop(state, top);
    return false;
}

std::string toJson(lua_State* state, int index) {
    std::string out;
    lua_pushvalue(state, index);
    write(state, out, 0);
    lua_pop(state, 1);
    return out;
}

} // namespace launcher
