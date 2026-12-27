#include "app/colors.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>

using namespace aui;

namespace launcher {

std::optional<Color> colorOf(const std::string& text) {
    uint32_t value = 0;
    const char* const end = text.data() + text.size();
    if ((text.size() != 7 && text.size() != 9) || text[0] != '#' ||
        std::from_chars(text.data() + 1, end, value, 16).ptr != end)
        return std::nullopt;
    if (text.size() == 7)
        value = value << 8 | 0xFF;
    const auto part = [&](int shift) { return static_cast<double>(value >> shift & 0xFF) / 255; };
    return Color(part(24), part(16), part(8), part(0));
}

std::string textOf(const Color& color) {
    const auto part = [](float value) { return std::lround(std::clamp(value, 0.0f, 1.0f) * 255); };
    std::string text = std::format("#{:02x}{:02x}{:02x}", part(color.red), part(color.green), part(color.blue));
    return color.opacity < 1 ? text + std::format("{:02x}", part(color.opacity)) : text;
}

} // namespace launcher
