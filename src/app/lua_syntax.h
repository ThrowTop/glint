#pragma once

#include "aui_syntax.h"

#include <string_view>

namespace launcher {

// Lua's words, texts, numbers and comments, one line at a time, for aui::SyntaxHighlighting. The state tells which long
// text or comment ([[ ]], [==[ ]==]) is still open.
std::uint32_t luaLine(aui::Str line, std::uint32_t state, aui::SyntaxLineWriter& out);

// For a text that is not Lua.
inline std::uint32_t plainLine(aui::Str, std::uint32_t, aui::SyntaxLineWriter&) { return 0; }

} // namespace launcher
