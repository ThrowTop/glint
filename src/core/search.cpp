#include "core/search.h"

#include <algorithm>
#include <utility>

namespace launcher {
namespace {

std::vector<FoldedText> foldWords(std::string_view text) {
    std::vector<FoldedText> words;
    while (!text.empty()) {
        const size_t end = std::min(text.find(' '), text.size());
        if (FoldedText word = fold(text.substr(0, end)); !word.letters.empty())
            words.push_back(std::move(word));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return words;
}

// From 0 to 1, rising with every use but ever more slowly.
double share(double weight) { return weight / (weight + 1); }

// The same for items: less than this is weak.
constexpr double goodScore = goodMatch - 60;

double kindScore(ItemKind kind) {
    switch (kind) {
    case ItemKind::application:
    case ItemKind::link:
    case ItemKind::command: return 0;
    case ItemKind::extra: return -250;
    case ItemKind::setting: return -30;
    case ItemKind::control: return -35; // below the page of the same name
    }
    return 0;
}

} // namespace

void joinOlderPages(std::vector<Item>& items) {
    for (Item& page : items) {
        if (page.kind != ItemKind::setting)
            continue;
        const auto control = std::ranges::find_if(
            items, [&](const Item& item) { return item.kind == ItemKind::control && item.title == page.title; });
        if (control == items.end())
            continue;
        page.older = control->id;
        page.keywords += (page.keywords.empty() ? "" : " ") + control->keywords;
        control->title.clear();
    }
    std::erase_if(items, [](const Item& item) { return item.kind == ItemKind::control && item.title.empty(); });
}

bool beginsLike(std::string_view query, std::string_view name) {
    constexpr int wordBegins = 800;
    const FoldedText text = fold(name);
    if (matchScore(fold(query).letters, text) >= wordBegins)
        return true;
    const std::vector<FoldedText> words = foldWords(query);
    return words.size() > 1 && std::ranges::all_of(words,
                                   [&](const FoldedText& word) { return matchScore(word.letters, text) >= wordBegins; });
}

Search::Search(std::vector<Item> items, bool inOrder) : items_(std::move(items)), inOrder_(inOrder) {
    texts_.reserve(items_.size());
    for (const Item& item : items_) {
        texts_.push_back({fold(item.title), foldWords(item.keywords), {}});
        for (const std::string& alias : item.aliases)
            texts_.back().aliases.push_back(fold(alias));
    }
}

const Item* Search::named(std::string_view title) const {
    const std::vector<Result> found = find(title, {}, {}, 0, 1);
    return found.empty() ? nullptr : found.front().item;
}

std::vector<Result> Search::find(
    std::string_view query, const History& history, const Pins& pins, int64_t now, size_t limit) const {
    const std::u32string whole = fold(query).letters;
    const std::vector<FoldedText> words = foldWords(query);
    const bool blank = query.find_first_not_of(' ') == std::string_view::npos;
    const auto uses = history.uses(whole, now);

    const auto best = [](std::u32string_view text, const Texts& texts, ItemKind kind, auto score) {
        int result = score(text, texts.title);
        // A program's file name is nearly its title. A settings page's keywords only say what it is about: "blue" is
        // Bluetooth before it is Night Light.
        const int less = kind == ItemKind::setting || kind == ItemKind::control ? 210 : 40;
        for (const FoldedText& keyword : texts.keywords)
            result = std::max(result, score(text, keyword) - less);
        for (const FoldedText& alias : texts.aliases) {
            // An alias typed in full is meant, even where it is also another item's title.
            const int match = score(text, alias);
            result = std::max(result, match >= 1000 ? match + 100 : match - 20);
        }
        return result;
    };

    struct Candidate {
        Result result;
        double chosen = 0;
        size_t pin = 0; // from 1 for the topmost, 0 for none
    };
    std::vector<Candidate> candidates;

    const auto collect = [&](auto score) {
        for (size_t i = 0; i < items_.size(); ++i) {
            int match = best(whole, texts_[i], items_[i].kind, score);
            if (words.size() > 1) {
                // Every word on its own, in any order, in the title or the keywords.
                int weakest = 1000;
                for (const FoldedText& word : words)
                    weakest = std::min(weakest, best(word.letters, texts_[i], items_[i].kind, score));
                match = std::max(match, weakest - 60);
            }
            if (match <= 0)
                continue;
            History::Use use;
            if (const auto found = uses.find(items_[i].id); found != uses.end())
                use = found->second;
            const double total = match + kindScore(items_[i].kind) + 300 * share(use.longerQuery) + 60 * share(use.any);
            candidates.push_back({{&items_[i], total}, use.sameQuery, 0});
        }
    };

    if (blank) {
        for (const Item& item : items_) {
            if (const auto found = uses.find(item.id); found != uses.end())
                candidates.push_back({{&item, found->second.any}, 0, 0});
        }
    } else if (!whole.empty()) {
        collect(matchScore);
        if (std::ranges::none_of(
                candidates, [&](const Candidate& candidate) { return candidate.result.score >= goodScore; })) {
            // Nothing begins like the query, so it may be mistyped.
            candidates.clear();
            collect([](std::u32string_view text, const FoldedText& in) {
                return std::max(matchScore(text, in), typoScore(text, in));
            });
        }
    }

    if (blank || !whole.empty()) {
        const std::vector<std::string> pinned = pins.of(whole);
        for (size_t i = 0; i < pinned.size(); ++i) {
            const auto known = std::ranges::find(
                candidates, pinned[i], [](const Candidate& c) { return std::string_view(c.result.item->id); });
            if (known != candidates.end())
                known->pin = i + 1;
            else if (const auto item = std::ranges::find(items_, pinned[i], &Item::id); item != items_.end())
                candidates.push_back({{&*item, 0}, 0, i + 1});
        }
    }

    // After the pins, what was chosen for this query before comes first, whatever its score.
    std::ranges::sort(candidates, [this](const Candidate& a, const Candidate& b) {
        if (a.pin != b.pin)
            return b.pin == 0 || (a.pin != 0 && a.pin < b.pin);
        if (a.chosen != b.chosen)
            return a.chosen > b.chosen;
        if (a.result.score != b.result.score)
            return a.result.score > b.result.score;
        if (inOrder_)
            return a.result.item < b.result.item;
        return std::pair(std::string_view(a.result.item->title), std::string_view(a.result.item->id)) <
               std::pair(std::string_view(b.result.item->title), std::string_view(b.result.item->id));
    });

    std::vector<Result> results;
    for (const Candidate& candidate : candidates) {
        if (results.size() == limit)
            break;
        results.push_back(candidate.result);
        results.back().weak = !blank && !candidate.pin && !candidate.chosen && candidate.result.score < goodScore;
    }
    return results;
}

} // namespace launcher
