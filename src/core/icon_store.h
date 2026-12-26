#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace launcher {

// Square, 4 bytes a pixel: blue, green, red, alpha, with the colors multiplied by the alpha.
using IconPixels = std::vector<uint8_t>;

// The icons of the index, in memory and in one file. Rows have theirs at once, without asking Windows.
class IconStore {
public:
    // Large enough for a row at 200% scaling.
    static constexpr int size = 64;

    struct Icon {
        // What the icon was read from: a file's time or an app's version. Another one means reading it again.
        std::string stamp;
        // Shared, so that copying the store costs next to nothing.
        std::shared_ptr<const IconPixels> pixels;
    };

    const Icon* find(std::string_view key) const;

    std::unordered_map<std::string, Icon> icons;
};

// Empty for a file that is missing, damaged or has another size of icons.
IconStore loadIcons(const std::filesystem::path& file);
bool saveIcons(const std::filesystem::path& file, const IconStore& store);

} // namespace launcher
