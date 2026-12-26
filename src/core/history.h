#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace launcher {

// What was chosen for which query. A choice counts half as much after two weeks.
class History {
public:
    struct Record {
        std::u32string query; // folded
        std::string item;
        double weight = 0; // at the time of the last choice
        int64_t last = 0;  // Unix seconds
    };

    struct Use {
        double sameQuery = 0;
        // Chosen for a longer query that begins with this one.
        double longerQuery = 0;
        double any = 0;
    };

    void choose(std::u32string_view query, std::string_view item, int64_t now);
    std::unordered_map<std::string_view, Use> uses(std::u32string_view query, int64_t now) const;

    // Drops what no longer counts.
    void prune(int64_t now);

    std::vector<Record> records;
};

} // namespace launcher
