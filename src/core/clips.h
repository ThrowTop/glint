#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

enum class ClipKind { text, picture, files };

// Something that was copied.
struct Clip {
    uint64_t id = 0;
    ClipKind kind = ClipKind::text;
    bool pinned = false;
    bool apart = false; // its content is in a file of its own
    int64_t time = 0;   // in seconds since 1970
    uint64_t bytes = 0;
    uint64_t hash = 0;
    std::string text; // or the size of a picture, "1920 × 1080", or the paths of files, one in each line; empty for a text that is apart
    bool operator==(const Clip&) const = default;
};

// Of those that are not pinned.
struct ClipLimits {
    size_t count = 500;
    uint64_t bytes = 200 * 1024 * 1024;
    bool operator==(const ClipLimits&) const = default;
};

uint64_t clipHash(std::string_view content);

// What was copied, the latest first, without the contents that are apart.
class Clips {
public:
    struct Added {
        uint64_t id = 0;    // of the one that is first now; 0 when it is too large to keep
        bool known = false; // it was there already, and only moved
        std::vector<Clip> dropped;
    };
    // Gives it an id. The pinned ones neither go nor count.
    Added add(Clip clip, const ClipLimits& limits);
    bool pin(uint64_t id, bool pinned);
    std::optional<Clip> remove(uint64_t id);
    // All but the pinned ones.
    std::vector<Clip> clear();

    std::vector<Clip> all;
    uint64_t last = 0; // id
};

std::string writeClips(const Clips& clips);
// Nothing for what writeClips has not written.
std::optional<Clips> readClips(std::string_view content);

} // namespace launcher
