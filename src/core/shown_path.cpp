#include "core/shown_path.h"

namespace launcher {

namespace {

bool isSlash(char letter) { return letter == '\\' || letter == '/'; }

// How long the drive ("C:\") or the beginning of a server ("\\") is; 0 when the text is not a path from its first letter to its last.
size_t rootOf(std::string_view text) {
    size_t root = 0;
    if (text.size() > 3 && ((text[0] | 0x20) >= 'a' && (text[0] | 0x20) <= 'z') && text[1] == ':' && isSlash(text[2]))
        root = 3;
    else if (text.size() > 3 && text.starts_with("\\\\") && !isSlash(text[2]) && text[2] != ' ')
        root = 2;
    if (!root)
        return 0;
    for (const char letter : text.substr(root))
        if (static_cast<unsigned char>(letter) < 0x20 || std::string_view("<>:\"|?*").contains(letter))
            return 0;
    return root;
}

} // namespace

std::vector<std::string> shorterPaths(std::string_view text, bool after) {
    size_t begin = 0, end = text.size();
    // As Explorer copies it.
    if (text.size() > 2 && text.front() == '"' && text.back() == '"')
        ++begin, --end;
    size_t root = rootOf(text.substr(begin, end - begin));
    for (size_t at = 0; after && !root && at < text.size(); ++at)
        for (const std::string_view between : {std::string_view(" \u00B7 "), std::string_view("  ")})
            if (!root && text.substr(at).starts_with(between)) {
                begin = at + between.size();
                root = rootOf(text.substr(begin));
            }
    if (!root)
        return {};

    // Where each part begins. The slashes after a part belong to it.
    std::vector<size_t> parts;
    for (size_t at = begin + root; at < end; ++at)
        if (!isSlash(text[at]) && (at == begin + root || isSlash(text[at - 1])))
            parts.push_back(at);
    if (parts.empty())
        return {};
    const std::string_view before = text.substr(0, begin), last = text.substr(parts.back());
    std::vector<std::string> shorter;
    const auto add = [&](size_t to) { shorter.push_back(std::string(text.substr(0, to)) + "\u2026" + std::string(last)); };
    for (size_t kept = parts.size() - 1; kept-- > 1;) {
        size_t to = parts[kept];
        while (isSlash(text[to - 1]))
            --to;
        add(to);
    }
    // Only the drive, which is nothing without its slash.
    if (root == 3 && parts.size() > 1)
        add(begin + root);
    add(begin);
    shorter.push_back(std::string(before) + std::string(last));
    return shorter;
}

} // namespace launcher
