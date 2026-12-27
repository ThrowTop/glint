#include "core/emoji_font.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>
#include <system_error>

namespace launcher {
namespace {

constexpr uint32_t mostTables = 256, mostEncodings = 64, mostRanges = 0x10000;

uint32_t number(std::string_view bytes, size_t at, size_t size) {
    uint32_t value = 0;
    for (size_t i = 0; i < size; ++i)
        value = value << 8 | static_cast<unsigned char>(bytes[at + i]);
    return value;
}

class Reader {
public:
    explicit Reader(const std::filesystem::path& file) : file_(file, std::ios::binary) {
        std::error_code error;
        const auto size = std::filesystem::file_size(file, error);
        if (!error)
            size_ = size;
    }
    bool open() const { return file_.is_open(); }
    uint64_t size() const { return size_; }
    // Empty when the file does not have all of it.
    std::string read(uint64_t from, size_t size) {
        if (from > size_ || size > size_ - from)
            return {};
        std::string bytes(size, '\0');
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(from));
        return file_.read(bytes.data(), static_cast<std::streamsize>(size)) ? bytes : std::string();
    }

private:
    std::ifstream file_;
    uint64_t size_ = 0;
};

// Format 12, which every font with characters above U+FFFF has.
std::vector<std::pair<uint32_t, uint32_t>> charactersOf(Reader& reader, uint64_t table) {
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    const std::string start = reader.read(table, 4);
    if (start.empty())
        return ranges;
    const uint32_t encodings = std::min(number(start, 2, 2), mostEncodings);
    const std::string list = reader.read(table + 4, encodings * 8);
    for (size_t i = 0; i * 8 < list.size() && ranges.empty(); ++i) {
        const uint64_t part = table + number(list, i * 8 + 4, 4);
        const std::string head = reader.read(part, 16);
        if (head.empty() || number(head, 0, 2) != 12 || number(head, 12, 4) > mostRanges)
            continue;
        const std::string groups = reader.read(part + 16, size_t{number(head, 12, 4)} * 12);
        for (size_t at = 0; at < groups.size(); at += 12) {
            const uint32_t first = number(groups, at, 4), last = number(groups, at + 4, 4);
            if (first <= last && last <= 0x10FFFF)
                ranges.emplace_back(first, last);
        }
    }
    std::ranges::sort(ranges);
    std::vector<std::pair<uint32_t, uint32_t>> joined;
    for (const auto& [first, last] : ranges) {
        if (!joined.empty() && first <= joined.back().second + 1)
            joined.back().second = std::max(joined.back().second, last);
        else
            joined.emplace_back(first, last);
    }
    return joined;
}

} // namespace

bool EmojiFont::has(uint32_t character) const {
    const auto after = std::ranges::upper_bound(characters, character, {}, &std::pair<uint32_t, uint32_t>::first);
    return after != characters.begin() && character <= std::prev(after)->second;
}

EmojiFont readEmojiFont(const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
        return {"This file is not there.", {}};
    Reader reader(file);
    if (!reader.open())
        return {"This file cannot be opened.", {}};
    constexpr const char* noFont = "This file is no font, or it is damaged.";
    uint64_t start = 0;
    std::string head = reader.read(0, 16);
    // Several fonts in one file: the first counts.
    if (head.starts_with("ttcf")) {
        start = number(head, 12, 4);
        head = reader.read(start, 12);
    }
    if (head.empty() || (!head.starts_with(std::string_view("\0\1\0\0", 4)) && !head.starts_with("OTTO") && !head.starts_with("true")))
        return {noFont, {}};
    const uint32_t count = number(head, 4, 2);
    const std::string list = count <= mostTables ? reader.read(start + 12, size_t{count} * 16) : std::string();
    std::map<std::string, uint64_t, std::less<>> tables;
    for (size_t at = 0; at < list.size(); at += 16) {
        const uint64_t from = number(list, at + 8, 4), size = number(list, at + 12, 4);
        if (from + size > reader.size())
            return {noFont, {}};
        tables[list.substr(at, 4)] = from;
    }
    if (!tables.contains("cmap") || !tables.contains("head"))
        return {noFont, {}};
    if (!(tables.contains("COLR") && tables.contains("CPAL")) && !(tables.contains("CBDT") && tables.contains("CBLC")) &&
        !tables.contains("sbix"))
        return {"This font has no emoji in color.", {}};
    EmojiFont font{"", charactersOf(reader, tables["cmap"])};
    if (font.characters.empty())
        font.problem = "This font does not say which emoji it has.";
    return font;
}

} // namespace launcher
