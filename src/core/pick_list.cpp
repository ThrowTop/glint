#include "core/pick_list.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <utility>

namespace launcher {
namespace {

// As a row shows it: one line, and not endless.
void shorten(std::string& text) {
    size_t letters = 0, end = 0;
    for (; end < text.size(); ++end) {
        const auto c = static_cast<unsigned char>(text[end]);
        if ((c & 0xC0) != 0x80 && ++letters > PickLimits::text)
            break;
        if (c < ' ' || c == 0x7F)
            text[end] = ' ';
    }
    text.resize(end);
}

void put(std::string& data, size_t number) {
    const auto value = static_cast<uint32_t>(number);
    data.append(reinterpret_cast<const char*>(&value), sizeof(value));
}

void put(std::string& data, const std::string& text) {
    put(data, text.size());
    data += text;
}

struct Reader {
    std::string_view rest;
    bool good = true;

    uint32_t number() {
        uint32_t value = 0;
        if (rest.size() < sizeof(value)) {
            good = false;
            return 0;
        }
        std::memcpy(&value, rest.data(), sizeof(value));
        rest.remove_prefix(sizeof(value));
        return value;
    }
    std::string text() {
        const uint32_t size = number();
        if (size > rest.size()) {
            good = false;
            return {};
        }
        std::string value(rest.substr(0, size));
        rest.remove_prefix(size);
        return value;
    }
};

constexpr std::string PickItem::* fields[] = {&PickItem::title, &PickItem::subtitle, &PickItem::icon, &PickItem::iconOf,
    &PickItem::symbol, &PickItem::color, &PickItem::accessory};

std::vector<Item> itemsOf(const PickList& list) {
    std::vector<Item> items;
    items.reserve(list.items.size());
    for (const PickItem& item : list.items)
        items.push_back({.title = item.title, .keywords = item.subtitle});
    return items;
}

} // namespace

std::optional<std::string> addPick(PickInput& input, PickItem item, std::string value, size_t place) {
    if (input.values.size() == PickLimits::items)
        return std::format("There are more than {} items.", PickLimits::items);
    for (const auto field : {&PickItem::title, &PickItem::subtitle, &PickItem::symbol, &PickItem::accessory})
        shorten(item.*field);
    input.list.items.push_back(std::move(item));
    input.values.push_back(std::move(value));
    input.places.push_back(place);
    return std::nullopt;
}

std::expected<PickInput, std::string> readPickLines(std::string_view text) {
    PickInput input;
    for (size_t place = 0; !text.empty(); ++place) {
        const size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (line.find_first_not_of(" \t") == std::string_view::npos)
            continue;
        if (auto problem = addPick(input, {.title = std::string(line)}, std::string(line), place))
            return std::unexpected(std::move(*problem));
    }
    return input;
}

std::string packed(const PickList& list) {
    std::string data;
    put(data, list.prompt);
    put(data, list.selected);
    put(data, list.items.size());
    for (const PickItem& item : list.items) {
        for (const auto field : fields)
            put(data, item.*field);
    }
    return data;
}

std::optional<PickList> unpacked(std::string_view data) {
    Reader reader{data};
    PickList list{.prompt = reader.text()};
    list.selected = reader.number();
    const size_t count = reader.number();
    if (!reader.good || !count || count > PickLimits::items || list.selected >= count)
        return std::nullopt;
    list.items.resize(count);
    for (PickItem& item : list.items) {
        for (const auto field : fields)
            item.*field = reader.text();
    }
    if (!reader.good || !reader.rest.empty())
        return std::nullopt;
    return list;
}

Pick::Pick(PickList given)
    : list(std::move(given)), plain(std::ranges::all_of(list.items, [](const PickItem& item) {
          return item.icon.empty() && item.iconOf.empty() && item.symbol.empty() && item.color.empty();
      })),
      search(itemsOf(list), true) {}

std::vector<size_t> Pick::find(std::string_view query) const {
    std::vector<size_t> found;
    const size_t count = list.items.size();
    if (query.find_first_not_of(' ') == std::string_view::npos) {
        // With the selected one among them.
        const size_t before = list.selected < PickLimits::rows ? 0 : list.selected - PickLimits::rows / 2;
        const size_t first = count <= PickLimits::rows ? 0 : std::min(before, count - PickLimits::rows);
        for (size_t i = first; i < std::min(count, first + PickLimits::rows); ++i)
            found.push_back(i);
        return found;
    }
    for (const Result& result : search.find(query, {}, {}, 0, PickLimits::rows))
        found.push_back(static_cast<size_t>(result.item - search.items().data()));
    return found;
}

} // namespace launcher
