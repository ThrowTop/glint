#include "app/keys.h"

#include <format>
#include <utility>

using namespace aui;

namespace launcher {

std::string shortcutOf(const KeyPress& press) {
    std::string text;
    if (press.modifiers.contains(EventModifiers::Control))
        text += "ctrl+";
    if (press.modifiers.contains(EventModifiers::Option))
        text += "alt+";
    const char32_t key = press.key.character;
    const bool function = key >= NSF1FunctionKey && key < NSF1FunctionKey + 24;
    if (text.empty() && !function)
        return "";
    if (press.modifiers.contains(EventModifiers::Shift))
        text += "shift+";
    if (function)
        return std::format("{}f{}", text, static_cast<int>(key - NSF1FunctionKey) + 1);
    const std::pair<KeyEquivalent, const char*> named[] = {{KeyEquivalent::Return, "enter"},
        {KeyEquivalent::DeleteForward, "delete"}, {KeyEquivalent::Space, "space"}, {KeyEquivalent::Tab, "tab"},
        {KeyEquivalent::LeftArrow, "left"}, {KeyEquivalent::RightArrow, "right"}, {KeyEquivalent::UpArrow, "up"},
        {KeyEquivalent::DownArrow, "down"}};
    for (const auto& [named, name] : named) {
        if (press.key == named)
            return text + name;
    }
    if (key >= 'A' && key <= 'Z')
        return text + static_cast<char>(key - 'A' + 'a');
    return key > ' ' && key < 0x7F ? text + static_cast<char>(key) : "";
}

std::string shownShortcut(const std::string& shortcut) {
    std::string text = shortcut;
    bool first = true;
    for (char& c : text) {
        if (first && c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
        first = c == '+';
    }
    return text;
}

} // namespace launcher
