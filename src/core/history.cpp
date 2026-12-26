#include "core/history.h"

#include <algorithm>
#include <cmath>

namespace launcher {
namespace {

double weightAt(const History::Record& record, int64_t now) {
    constexpr double halfLife = 14.0 * 24 * 60 * 60;
    // The clock can have been set back.
    const auto age = static_cast<double>(std::max<int64_t>(0, now - record.last));
    return record.weight * std::exp2(-age / halfLife);
}

} // namespace

void History::choose(std::u32string_view query, std::string_view item, int64_t now) {
    const auto found = std::ranges::find_if(
        records, [&](const Record& record) { return record.query == query && record.item == item; });
    if (found == records.end()) {
        records.push_back({std::u32string(query), std::string(item), 1, now});
        return;
    }
    found->weight = weightAt(*found, now) + 1;
    found->last = now;
}

std::unordered_map<std::string_view, History::Use> History::uses(std::u32string_view query, int64_t now) const {
    std::unordered_map<std::string_view, Use> result;
    for (const Record& record : records) {
        const double weight = weightAt(record, now);
        Use& use = result[record.item];
        use.any += weight;
        if (record.query == query)
            use.sameQuery += weight;
        else if (record.query.starts_with(query))
            use.longerQuery += weight;
    }
    return result;
}

void History::prune(int64_t now) {
    std::erase_if(records, [now](const Record& record) { return weightAt(record, now) < 0.02; });
}

} // namespace launcher
