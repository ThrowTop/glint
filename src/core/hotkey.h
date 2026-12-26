#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace launcher {

// A shortcut as RegisterHotKey takes it.
struct Hotkey {
    uint32_t modifiers = 0; // MOD_ALT, MOD_CONTROL, MOD_SHIFT, MOD_WIN
    uint32_t key = 0;       // a virtual key
    bool operator==(const Hotkey&) const = default;
};

// "alt+space", "ctrl+shift+k", "f13". Nothing without a key, or for a plain letter, which could then not be typed.
std::optional<Hotkey> parseHotkey(std::string_view text);

} // namespace launcher
