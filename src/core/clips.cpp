#include "core/clips.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <iterator>
#include <utility>

namespace launcher {
namespace {

constexpr std::string_view header = "launcher clips 1 ";

} // namespace

uint64_t clipHash(std::string_view content) {
    uint64_t hash = 0xcbf29ce484222325;
    for (const char c : content)
        hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001b3;
    return hash;
}

Clips::Added Clips::add(Clip clip, const ClipLimits& limits) {
    Added added;
    const auto same = std::ranges::find_if(all, [&](const Clip& known) {
        return known.hash == clip.hash && known.bytes == clip.bytes && known.kind == clip.kind;
    });
    if (same != all.end()) {
        same->time = clip.time;
        std::rotate(all.begin(), same, same + 1);
        added.known = true;
    } else if (clip.bytes > limits.bytes || !limits.count) {
        return added;
    } else {
        clip.id = ++last;
        clip.pinned = false;
        all.insert(all.begin(), std::move(clip));
    }
    added.id = all.front().id;

    size_t count = 0;
    uint64_t bytes = 0;
    bool full = false;
    std::erase_if(all, [&](Clip& each) {
        if (each.pinned)
            return false;
        // Once one has to go, so do all that are older.
        full = full || count + 1 > limits.count || bytes + each.bytes > limits.bytes;
        if (full && each.id != added.id) {
            added.dropped.push_back(std::move(each));
            return true;
        }
        ++count;
        bytes += each.bytes;
        return false;
    });
    return added;
}

bool Clips::pin(uint64_t id, bool pinned) {
    const auto clip = std::ranges::find(all, id, &Clip::id);
    if (clip == all.end())
        return false;
    clip->pinned = pinned;
    return true;
}

std::optional<Clip> Clips::remove(uint64_t id) {
    const auto clip = std::ranges::find(all, id, &Clip::id);
    if (clip == all.end())
        return std::nullopt;
    Clip removed = std::move(*clip);
    all.erase(clip);
    return removed;
}

std::vector<Clip> Clips::clear() {
    std::vector<Clip> removed;
    std::erase_if(all, [&](Clip& clip) {
        if (clip.pinned)
            return false;
        removed.push_back(std::move(clip));
        return true;
    });
    return removed;
}

// A line of numbers for each, then its text, which can have lines of its own.
std::string writeClips(const Clips& clips) {
    std::string content = std::format("{}{}\n", header, clips.last);
    for (const Clip& clip : clips.all) {
        std::format_to(std::back_inserter(content), "{} {} {} {} {} {} {} {}\n", clip.id, static_cast<int>(clip.kind), clip.pinned ? 1 : 0,
            clip.apart ? 1 : 0, clip.time, clip.bytes, clip.hash, clip.text.size());
        content += clip.text;
        content += '\n';
    }
    return content;
}

std::optional<Clips> readClips(std::string_view content) {
    if (!content.starts_with(header))
        return std::nullopt;
    content.remove_prefix(header.size());
    // The number before the given letter.
    const auto next = [&content](auto& number, char ending) {
        const auto [end, error] = std::from_chars(content.data(), content.data() + content.size(), number);
        const auto length = static_cast<size_t>(end - content.data());
        if (error != std::errc() || length == content.size() || *end != ending)
            return false;
        content.remove_prefix(length + 1);
        return true;
    };
    Clips clips;
    if (!next(clips.last, '\n'))
        return std::nullopt;
    while (!content.empty()) {
        Clip clip;
        int kind = 0, pinned = 0, apart = 0;
        size_t length = 0;
        if (!next(clip.id, ' ') || !next(kind, ' ') || !next(pinned, ' ') || !next(apart, ' ') || !next(clip.time, ' ') ||
            !next(clip.bytes, ' ') || !next(clip.hash, ' ') || !next(length, '\n') || length >= content.size() ||
            content[length] != '\n')
            return std::nullopt;
        if (kind < 0 || kind > static_cast<int>(ClipKind::files))
            return std::nullopt;
        clip.kind = static_cast<ClipKind>(kind);
        clip.pinned = pinned;
        clip.apart = apart;
        clip.text = content.substr(0, length);
        content.remove_prefix(length + 1);
        clips.all.push_back(std::move(clip));
    }
    return clips;
}

} // namespace launcher
