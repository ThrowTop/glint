#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// Items the owner set as topmost for a query. The latest is first.
class Pins {
public:
    struct Record {
        std::u32string query; // folded
        std::string item;
        bool operator==(const Record&) const = default;
    };

    bool has(std::u32string_view query, std::string_view item) const {
        return std::ranges::any_of(records, [&](const Record& r) { return r.query == query && r.item == item; });
    }
    void add(std::u32string_view query, std::string_view item) {
        remove(query, item);
        records.insert(records.begin(), {std::u32string(query), std::string(item)});
    }
    void remove(std::u32string_view query, std::string_view item) {
        std::erase_if(records, [&](const Record& r) { return r.query == query && r.item == item; });
    }
    std::vector<std::string> of(std::u32string_view query) const {
        std::vector<std::string> items;
        for (const Record& record : records) {
            if (record.query == query)
                items.push_back(record.item);
        }
        return items;
    }

    std::vector<Record> records;
};

} // namespace launcher
