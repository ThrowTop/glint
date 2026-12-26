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
};

class Search {
public:
    explicit Search(std::vector<Item> items);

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
};

} // namespace launcher
