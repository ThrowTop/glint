#pragma once

#include "aui.h"

#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace launcher {

// Reads pictures for the rows on a few threads, which end when there is nothing more to read. For the main thread.
class Pictures {
public:
    enum class Source {
        image, // a file, or an address on the web
        icon,  // of a file or program
        seen   // an image for a row in sight: read before the others, and forgotten when many newer ones were asked for
    };

    // The function is called on the main thread when there are new ones.
    explicit Pictures(std::function<void()> changed);
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    // Empty until it is read, and for what cannot be read. The size is that of the longer side in pixels; icons have
    // their own.
    aui::NSImage find(Source source, const std::string& of, int size);
    // Keeps the small ones used last, so the next opening has them at once: not all, because each file shown has its own.
    void closed();

private:
    struct Wanted {
        std::string key;
        Source source;
        std::string of;
        int size;
    };
    struct Work;

    static void read(const std::shared_ptr<Work>& work);
    void take();

    struct Kept {
        aui::NSImage image; // empty while it is read, and when it cannot be
        uint64_t used = 0;  // the larger, the later
    };

    void use(const std::string& key);

    std::function<void()> changed_;
    std::unordered_map<std::string, Kept> images_;
    uint64_t uses_ = 0;
    std::vector<std::string> seen_; // keys, the one asked for last at the end
    std::shared_ptr<Work> work_;
};

} // namespace launcher
