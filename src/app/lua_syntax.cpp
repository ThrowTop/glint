#include "app/lua_syntax.h"

#include <algorithm>

using namespace aui;

namespace launcher {
namespace {

constexpr std::string_view keywords[] = {"and", "break", "do", "else", "elseif", "end", "for", "function", "goto", "if", "in",
    "local", "not", "or", "repeat", "return", "then", "until", "while"};
constexpr std::string_view constants[] = {"false", "nil", "self", "true"};

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

// How many = are in the [==[ at the place, or -1.
int longLevel(std::string_view line, size_t at) {
    if (at >= line.size() || line[at] != '[')
        return -1;
    size_t end = at + 1;
    while (end < line.size() && line[end] == '=')
        ++end;
    return end < line.size() && line[end] == '[' ? static_cast<int>(end - at - 1) : -1;
}

// Behind the ]==], or npos.
size_t longEnd(std::string_view line, size_t at, size_t level) {
    const std::string end = "]" + std::string(level, '=') + "]";
    const size_t found = line.find(end, at);
    return found == std::string_view::npos ? found : found + end.size();
}

} // namespace

std::uint32_t luaLine(Str text, std::uint32_t state, SyntaxLineWriter& out) {
    const std::string_view line(text.data, text.size);
    size_t at = 0;
    const auto mark = [&](size_t end, SyntaxToken token) {
        out.mark(static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(end), token);
        at = end;
    };
    // The state is 0, or 1 and the level doubled, and 1 more for a comment.
    const auto goOn = [&](size_t from, size_t level, bool comment) {
        const size_t end = longEnd(line, from, level);
        mark(std::min(end, line.size()), comment ? SyntaxToken::Comment : SyntaxToken::String);
        return end == std::string_view::npos ? static_cast<std::uint32_t>(1 + level * 2 + (comment ? 1 : 0)) : 0;
    };
    if (state) {
        if (const std::uint32_t open = goOn(0, (state - 1) / 2, (state - 1) % 2))
            return open;
    }
    while (at < line.size()) {
        const char c = line[at];
        if (line.substr(at).starts_with("--")) {
            const int level = longLevel(line, at + 2);
            if (level < 0) {
                mark(line.size(), SyntaxToken::Comment);
            } else if (const std::uint32_t open = goOn(at + 4 + static_cast<size_t>(level), static_cast<size_t>(level), true)) {
                return open;
            }
        } else if (const int level = longLevel(line, at); level >= 0) {
            if (const std::uint32_t open = goOn(at + 2 + static_cast<size_t>(level), static_cast<size_t>(level), false))
                return open;
        } else if (c == '"' || c == '\'') {
            size_t end = at + 1;
            while (end < line.size() && line[end] != c)
                end += line[end] == '\\' ? 2 : 1;
            mark(std::min(end + 1, line.size()), SyntaxToken::String);
        } else if (isDigit(c) || (c == '.' && at + 1 < line.size() && isDigit(line[at + 1]))) {
            size_t end = at + 1;
            while (end < line.size() && (isDigit(line[end]) || isLetter(line[end]) ||
                                            (line[end] == '.' && !line.substr(end).starts_with(".."))))
                ++end;
            mark(end, SyntaxToken::Number);
        } else if (isLetter(c)) {
            size_t end = at + 1;
            while (end < line.size() && (isLetter(line[end]) || isDigit(line[end])))
                ++end;
            const std::string_view word = line.substr(at, end - at);
            const size_t next = line.find_first_not_of(' ', end);
            const char follows = next == std::string_view::npos ? ' ' : line[next];
            mark(end, std::ranges::contains(keywords, word)    ? SyntaxToken::Keyword
                      : std::ranges::contains(constants, word) ? SyntaxToken::Constant
                      : follows == '(' || follows == '{'       ? SyntaxToken::Function
                                                               : SyntaxToken::Plain);
        } else {
            ++at;
        }
    }
    return 0;
}

} // namespace launcher
