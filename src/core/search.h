#pragma once

#include "core/history.h"
#include "core/item.h"
#include "core/match.h"
#include "core/pins.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace launcher {

struct Result {
    const Item* item = nullptr; // owned by the Search
    double score = 0;
    // Only mistyped or in the middle of a word, and never chosen for the query. These come last.
    bool weak = false;
};

// Whether the name, or for each word of the query one in the name, begins like it.
bool beginsLike(std::string_view query, std::string_view name);

class Search {
public:
    // With inOrder those that match equally well stay in the order given, instead of by their names.
    explicit Search(std::vector<Item> items, bool inOrder = false);

    const std::vector<Item>& items() const { return items_; }

    // What is pinned to the query, then the best first. An empty query gives what was used most lately.
    std::vector<Result> find(
        std::string_view query, const History& history, const Pins& pins, int64_t now, size_t limit) const;

    // The item with this title, or else the one a query for it finds first.
    const Item* named(std::string_view title) const;

private:
    struct Texts {
        FoldedText title;
        std::vector<FoldedText> keywords;
        std::vector<FoldedText> aliases;
    };

    std::vector<Item> items_;
    std::vector<Texts> texts_;
    bool inOrder_;
};

} // namespace launcher
