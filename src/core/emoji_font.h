#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace launcher {

// What a font file says of itself, for emoji. Only its lists are read, some kilobytes, whatever its size. The file can be
// anything, so nothing in it is believed: what lies outside it or is too much counts as missing.
struct EmojiFont {
    std::string problem; // why it cannot be used, for the owner to read; empty when it can
    std::vector<std::pair<uint32_t, uint32_t>> characters; // first and last of each range, in order

    bool has(uint32_t character) const;
};

EmojiFont readEmojiFont(const std::filesystem::path& file);

} // namespace launcher
