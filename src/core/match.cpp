#include "core/match.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace launcher {
namespace {

char32_t decode(std::string_view text, size_t& at) {
    const auto lead = static_cast<unsigned char>(text[at++]);
    if (lead < 0x80)
        return lead;
    const int following = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
    if (following == 0)
        return U'\uFFFD';
    char32_t value = lead & (0x3F >> following);
    for (int i = 0; i < following; ++i) {
        if (at == text.size() || (static_cast<unsigned char>(text[at]) & 0xC0) != 0x80)
            return U'\uFFFD';
        value = value << 6 | (static_cast<unsigned char>(text[at++]) & 0x3F);
    }
    return value;
}

// U+00C0 to U+017F without their accents; a space is not a letter.
constexpr std::string_view plainLatin = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy"
                                        "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllll"
                                        "nnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
static_assert(plainLatin.size() == 0x180 - 0xC0);

enum class Class { separator, small, capital, digit };

Class classify(char32_t c, char32_t& folded) {
    folded = c;
    if (c < 0x80) {
        if (c >= 'A' && c <= 'Z') {
            folded = c + ('a' - 'A');
            return Class::capital;
        }
        if (c >= '0' && c <= '9')
            return Class::digit;
        // C++ and C# are not C.
        return (c >= 'a' && c <= 'z') || c == '+' || c == '#' ? Class::small : Class::separator;
    }
    if (c == U'\u00B9' || c == U'\u00B2' || c == U'\u00B3') {
        folded = c == U'\u00B9' ? '1' : c == U'\u00B2' ? '2' : '3';
        return Class::digit;
    }
    if (c < 0xC0)
        return Class::separator;
    if (c < 0x180) {
        folded = static_cast<unsigned char>(plainLatin[c - 0xC0]);
        if (folded == ' ')
            return Class::separator;
        return c < 0xDF ? Class::capital : Class::small;
    }
    if ((c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) {
        folded = c + 0x20;
        return Class::capital;
    }
    if (c >= 0x400 && c <= 0x40F) {
        folded = c + 0x50;
        return Class::capital;
    }
    const bool symbol = (c >= 0x2000 && c < 0x2C00) || (c >= 0x3000 && c < 0x3040) || (c >= 0xE000 && c < 0xF900) ||
                        c == 0xFFFD || c >= 0x1F000;
    return symbol ? Class::separator : Class::small;
}

// Whether the query is made of the beginnings of words, in order: "vscode", "csgo", "cs2".
bool matchesWordBeginnings(std::u32string_view query, const FoldedText& text) {
    // reached[j]: the query so far can end with its last letter at j.
    std::vector<bool> reached(text.letters.size());
    for (size_t i = 0; i < query.size(); ++i) {
        std::vector<bool> next(text.letters.size());
        bool earlier = i == 0;
        bool any = false;
        for (size_t j = 0; j < text.letters.size(); ++j) {
            const bool continues = i > 0 && j > 0 && reached[j - 1];
            if (text.letters[j] == query[i] && (continues || (earlier && text.wordStarts[j])))
                next[j] = any = true;
            earlier = earlier || reached[j];
        }
        if (!any)
            return false;
        reached = std::move(next);
    }
    return true;
}

// The fewest mistakes between the query and any beginning of the text, or more than the limit.
int typosInBeginning(std::u32string_view query, std::u32string_view text, int limit) {
    text = text.substr(0, query.size() + limit);
    const size_t width = text.size() + 1;
    std::vector<int> beforeLast(width), last(width), row(width);
    for (size_t j = 0; j < width; ++j)
        last[j] = static_cast<int>(j);
    for (size_t i = 1; i <= query.size(); ++i) {
        row[0] = static_cast<int>(i);
        for (size_t j = 1; j < width; ++j) {
            row[j] = std::min({last[j] + 1, row[j - 1] + 1, last[j - 1] + (query[i - 1] != text[j - 1])});
            if (i > 1 && j > 1 && query[i - 1] == text[j - 2] && query[i - 2] == text[j - 1])
                row[j] = std::min(row[j], beforeLast[j - 2] + 1);
        }
        if (std::ranges::min(row) > limit)
            return limit + 1;
        std::swap(beforeLast, last);
        std::swap(last, row);
    }
    return std::ranges::min(last);
}

// Up to 50 more the larger the part of the text that was typed, so "portal" finds "Portal 2" before "Portal Revolution".
int coverage(std::u32string_view query, const FoldedText& text) {
    return static_cast<int>(50 * std::min(query.size(), text.letters.size()) / text.letters.size());
}

} // namespace

FoldedText fold(std::string_view utf8) {
    FoldedText result;
    Class previous = Class::separator;
    for (size_t at = 0; at < utf8.size();) {
        const char32_t c = decode(utf8, at);
        // An apostrophe is inside a word: "Don't", "Liar's Bar".
        if (c == '\'' || c == U'\u2019')
            continue;
        char32_t folded = 0;
        const Class kind = classify(c, folded);
        if (kind != Class::separator) {
            // In "NVCleanstall" the C starts a word, which only the small letter after it shows.
            if (kind == Class::small && previous == Class::capital && result.letters.size() > 1)
                result.wordStarts.back() = true;
            const bool sameWord = kind == previous || (kind == Class::small && previous == Class::capital);
            result.letters.push_back(folded);
            result.wordStarts.push_back(!sameWord);
        }
        previous = kind;
    }
    return result;
}

int matchScore(std::u32string_view query, const FoldedText& text) {
    if (query.empty() || query.size() > text.letters.size())
        return 0;
    const int covered = coverage(query, text);
    if (text.letters.starts_with(query))
        return (query.size() == text.letters.size() ? 1000 : 900) + covered;
    size_t inWord = std::u32string::npos;
    for (size_t at = text.letters.find(query); at != std::u32string::npos; at = text.letters.find(query, at + 1)) {
        if (text.wordStarts[at])
            return 800 + covered;
        inWord = at;
    }
    if (matchesWordBeginnings(query, text))
        return goodMatch + covered;
    return inWord != std::u32string::npos && query.size() > 1 ? 500 + covered : 0;
}

int typoScore(std::u32string_view query, const FoldedText& text) {
    // In a short word one changed letter is another word.
    const int limit = query.size() >= 8 ? 2 : query.size() >= 4 ? 1 : 0;
    if (limit == 0)
        return 0;
    int fewest = limit + 1;
    for (size_t at = 0; at < text.letters.size(); ++at) {
        if (text.wordStarts[at])
            fewest = std::min(fewest, typosInBeginning(query, std::u32string_view(text.letters).substr(at), limit));
    }
    return fewest <= limit ? 450 - 100 * fewest + coverage(query, text) : 0;
}

} // namespace launcher
