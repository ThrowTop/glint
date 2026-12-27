#pragma once

#include "core/search.h"

#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// What another program gives to choose from. Only data: it is shown and nothing else, and the choice goes back as a number.
struct PickItem {
    std::string title, subtitle;
    std::string icon;   // an image file
    std::string iconOf; // a file or program to show with its own icon
    std::string symbol, color, accessory;
    bool operator==(const PickItem&) const = default;
};

struct PickList {
    std::string prompt;
    std::vector<PickItem> items;
    size_t selected = 0;
    bool operator==(const PickList&) const = default;
};

// What the program that asks keeps for itself: what it gives back for each item.
struct PickInput {
    PickList list;
    std::vector<std::string> values;
    std::vector<size_t> places; // in what was given, from 0
};

struct PickLimits {
    static constexpr size_t input = 16 * 1024 * 1024; // bytes
    static constexpr size_t items = 50'000;
    static constexpr size_t text = 400; // letters shown of one; what comes back is whole
    static constexpr size_t rows = 300; // shown at once; typing finds the others
    static constexpr size_t message = 48 * 1024 * 1024;
};

// One item in each line, without the empty lines. Otherwise what is wrong.
std::expected<PickInput, std::string> readPickLines(std::string_view text);
// Adds one, or says what is wrong.
std::optional<std::string> addPick(PickInput& input, PickItem item, std::string value, size_t place);

// For the way to the running launcher.
std::string packed(const PickList& list);
std::optional<PickList> unpacked(std::string_view data);

// A list ready to be searched.
struct Pick {
    explicit Pick(PickList list);
    // The items to show, by their place in the list, in its order or the best first.
    std::vector<size_t> find(std::string_view query) const;

    PickList list;
    bool plain; // no item has a picture, so there is no room for one
    Search search;
};

} // namespace launcher
