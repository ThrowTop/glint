#include "core/hotkey.h"

#include <algorithm>
#include <charconv>
#include <string>
#include <utility>

namespace launcher {
namespace {

constexpr std::pair<std::string_view, uint32_t> modifierNames[] = {
    {"alt", 1}, {"ctrl", 2}, {"control", 2}, {"shift", 4}, {"win", 8}};

constexpr std::pair<std::string_view, uint32_t> keyNames[] = {{"space", 0x20}, {"tab", 0x09}, {"enter", 0x0D},
    {"escape", 0x1B}, {"esc", 0x1B}, {"backspace", 0x08}, {"insert", 0x2D}, {"delete", 0x2E}, {"home", 0x24}, {"end", 0x23},
    {"pageup", 0x21}, {"pagedown", 0x22}, {"left", 0x25}, {"up", 0x26}, {"right", 0x27}, {"down", 0x28},
    {"pause", 0x13}, {"capslock", 0x14}};

uint32_t keyNamed(std::string_view name) {
    if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z')
        return static_cast<uint32_t>(name[0] - 'a' + 'A');
    if (name.size() == 1 && name[0] >= '0' && name[0] <= '9')
        return static_cast<uint32_t>(name[0]);
    if (name.size() > 1 && name[0] == 'f') {
        uint32_t number = 0;
        const auto [end, error] = std::from_chars(name.data() + 1, name.data() + name.size(), number);
        return error == std::errc() && end == name.data() + name.size() && number >= 1 && number <= 24 ? 0x6F + number
                                                                                                       : 0;
    }
    const auto found = std::ranges::find(keyNames, name, &std::pair<std::string_view, uint32_t>::first);
    return found == std::end(keyNames) ? 0 : found->second;
}

} // namespace

std::string plainShortcut(std::string_view text) {
    std::string plain;
    for (const char c : text) {
        if (c != ' ')
            plain += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    std::string_view key = plain;
    uint32_t held = 0;
    // The last letter can be a plus itself.
    for (size_t plus = key.find('+'); plus != std::string_view::npos && plus + 1 < key.size(); plus = key.find('+')) {
        const auto modifier =
            std::ranges::find(modifierNames, key.substr(0, plus), &std::pair<std::string_view, uint32_t>::first);
        if (modifier == std::end(modifierNames))
            return "";
        held |= modifier->second;
        key.remove_prefix(plus + 1);
    }
    if (key == "esc")
        key = "escape";
    if (key.empty() || (key.size() == 1 ? key[0] <= ' ' || key[0] >= 0x7F : !keyNamed(key)))
        return "";
    std::string result;
    for (const auto& [name, bit] : {std::pair{"ctrl+", 2u}, {"alt+", 1u}, {"shift+", 4u}, {"win+", 8u}}) {
        if (held & bit)
            result += name;
    }
    return result.append(key);
}

std::string panelShortcut(std::string_view text) {
    std::string shortcut = plainShortcut(text);
    if (shortcut.starts_with("ctrl+") || shortcut.starts_with("alt+"))
        return shortcut.contains("win+") ? "" : shortcut;
    const std::string_view key = std::string_view(shortcut).substr(shortcut.starts_with("shift+") ? 6 : 0);
    return key.size() > 1 && key != "space" && !key.starts_with("win+") ? shortcut : "";
}

std::optional<Hotkey> parseHotkey(std::string_view text) {
    std::string plain;
    for (const char c : text) {
        if (c != ' ')
            plain += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    Hotkey result;
    std::string_view rest = plain;
    for (size_t plus = rest.find('+'); plus != std::string_view::npos; plus = rest.find('+')) {
        const auto modifier =
            std::ranges::find(modifierNames, rest.substr(0, plus), &std::pair<std::string_view, uint32_t>::first);
        if (modifier == std::end(modifierNames))
            return std::nullopt;
        result.modifiers |= modifier->second;
        rest.remove_prefix(plus + 1);
    }
    result.key = keyNamed(rest);
    const bool functionKey = result.key >= 0x70 && result.key <= 0x87;
    const bool onlyShift = (result.modifiers & ~4u) == 0;
    if (result.key == 0 || (onlyShift && !functionKey))
        return std::nullopt;
    return result;
}

} // namespace launcher
