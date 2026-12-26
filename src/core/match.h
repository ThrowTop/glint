#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// Text as it is compared: small letters without accents, spaces or punctuation.
struct FoldedText {
    std::u32string letters;
    // Whether a word starts at each letter. "NVCleanstall" and "Counter-Strike 2" have two and three words.
    std::vector<bool> wordStarts;
};

FoldedText fold(std::string_view utf8);

// Scores below this are typing mistakes or the middle of a word.
inline constexpr int goodMatch = 700;

// How well the query, folded, matches the text; 0 when it does not.
int matchScore(std::u32string_view query, const FoldedText& text);

// The same for a query with typing mistakes: swapped, missing, extra or wrong letters.
int typoScore(std::u32string_view query, const FoldedText& text);

} // namespace launcher
