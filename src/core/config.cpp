#include "core/config.h"

#include "core/search.h"

#include <algorithm>
#include <format>
#include <utility>

namespace launcher {

std::vector<std::string> applyAliases(std::vector<Item>& items, const std::vector<Alias>& aliases) {
    std::vector<std::string> problems;
    if (aliases.empty())
        return problems;
    const Search search(items);
    for (const Alias& alias : aliases) {
        const bool file =
            alias.target.size() > 2 && alias.target[1] == ':' && (alias.target[2] == '\\' || alias.target[2] == '/');
        std::string id = alias.target;
        if (!file && !alias.target.contains("://")) {
            const Item* const named = search.named(alias.target);
            if (!named) {
                problems.push_back(std::format("alias \"{}\": nothing is called \"{}\"", alias.text, alias.target));
                continue;
            }
            id = named->id;
        }
        auto item = std::ranges::find(items, id, &Item::id);
        if (item == items.end()) {
            Item link;
            link.id = id;
            link.title = alias.title.empty() ? alias.target : alias.title;
            link.path = file ? alias.target : "";
            link.kind = ItemKind::link;
            items.push_back(std::move(link));
            item = items.end() - 1;
        }
        item->aliases.push_back(alias.text);
    }
    return problems;
}

} // namespace launcher
