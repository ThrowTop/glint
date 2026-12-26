#include "core/icon_store.h"

#include "core/store.h"

#include <cstring>
#include <optional>

namespace launcher {
namespace {

constexpr std::string_view header = "launcher icons 1\n";
constexpr size_t pixelBytes = size_t(IconStore::size) * IconStore::size * 4;

void append(std::string& content, uint32_t number) {
    content.append(reinterpret_cast<const char*>(&number), sizeof(number));
}

} // namespace

const IconStore::Icon* IconStore::find(std::string_view key) const {
    const auto found = icons.find(std::string(key));
    return found == icons.end() ? nullptr : &found->second;
}

IconStore loadIcons(const std::filesystem::path& file) {
    const std::optional<std::string> content = readFile(file);
    if (!content || !content->starts_with(header))
        return {};
    std::string_view rest = std::string_view(*content).substr(header.size());
    const auto number = [&rest](uint32_t& value) {
        if (rest.size() < sizeof(value))
            return false;
        std::memcpy(&value, rest.data(), sizeof(value));
        rest.remove_prefix(sizeof(value));
        return true;
    };
    IconStore store;
    uint32_t size = 0;
    if (!number(size) || size != IconStore::size)
        return {};
    while (!rest.empty()) {
        uint32_t key = 0, stamp = 0;
        if (!number(key) || !number(stamp) || rest.size() < size_t(key) + stamp + pixelBytes)
            return {};
        IconStore::Icon& icon = store.icons[std::string(rest.substr(0, key))];
        icon.stamp = rest.substr(key, stamp);
        rest.remove_prefix(size_t(key) + stamp);
        icon.pixels = std::make_shared<const IconPixels>(rest.begin(), rest.begin() + pixelBytes);
        rest.remove_prefix(pixelBytes);
    }
    return store;
}

bool saveIcons(const std::filesystem::path& file, const IconStore& store) {
    std::string content(header);
    content.reserve(content.size() + store.icons.size() * (pixelBytes + 200));
    append(content, IconStore::size);
    for (const auto& [key, icon] : store.icons) {
        if (!icon.pixels || icon.pixels->size() != pixelBytes)
            continue;
        append(content, static_cast<uint32_t>(key.size()));
        append(content, static_cast<uint32_t>(icon.stamp.size()));
        content += key;
        content += icon.stamp;
        content.append(reinterpret_cast<const char*>(icon.pixels->data()), icon.pixels->size());
    }
    return replaceFile(file, content);
}

} // namespace launcher
