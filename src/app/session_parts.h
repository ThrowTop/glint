#pragma once

// For the files of the session.

#include "app/session.h"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>

namespace launcher {

inline bool sameText(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

// How the history knows a command or item.
inline std::string idOf(const ExtensionCommand& command) {
    return command.keyword.empty() ? std::format("item:{}:{}", command.extension, command.title)
                                   : "command:" + (command.was.empty() ? command.keyword : command.was);
}

// Without what it is about, and one that is taken back is the same one.
inline std::string_view plainTitle(const RowAction& action) {
    return action.kind == ActionKind::pin || action.kind == ActionKind::unpin ? "Keep on Top" : std::string_view(action.title);
}

} // namespace launcher
