#pragma once

#include "core/clips.h"

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace launcher {

// The picture on the clipboard, which has to be open, as the content of a file: PNG or BMP. Empty when there is none.
std::string pictureOfClipboard();

// The paths of copied files, one in each line, from a CF_HDROP. Empty when it is not understood.
std::string pathsOfDrop(std::string_view drop);

// While there is one, nothing that is on the clipboard is recorded: Glint uses it for something of its own.
class ClipboardAside {
public:
    ClipboardAside();
    ~ClipboardAside();
    ClipboardAside(const ClipboardAside&) = delete;
    ClipboardAside& operator=(const ClipboardAside&) = delete;

private:
    uint32_t before_;
};

// What was copied, in a folder on this PC that only this user can read (DPAPI). In memory only while it is looked at.
// For any thread; waits for the disk.
class ClipboardHistory {
public:
    explicit ClipboardHistory(std::filesystem::path folder) : folder_(std::move(folder)) {}

    struct Entry {
        uint64_t id = 0;
        std::string text;    // of a picture, its size
        std::string picture; // a file for readProtected, or empty
        std::vector<std::string> files; // the paths of copied ones
        bool pinned = false;
        int64_t time = 0;
    };
    // The latest first, of these at most so many that are not pinned. The text can be anywhere in them. Nothing when it
    // cannot be read.
    std::optional<std::vector<Entry>> find(std::string_view text, size_t count, std::optional<ClipKind> kind = {});
    // False when it is too large, or cannot be saved.
    bool add(std::string content, ClipKind kind, int64_t time);
    enum class Copied { yes, no, missing };
    // Onto the clipboard. Files that are not there any more are left out; missing when none is.
    Copied copy(uint64_t id);
    bool pin(uint64_t id, bool pinned);
    bool remove(uint64_t id);
    // All but the pinned ones; all when they cannot be read.
    bool clear();
    // Those that are too many go with the next that is added. Neither this nor forget waits.
    void limit(ClipLimits limits);
    // Nobody looks at it any more.
    void forget();

private:
    bool load();
    bool save();
    void drop();
    std::filesystem::path fileOf(const Clip& clip) const;
    void removeFiles(const std::vector<Clip>& clips) const;

    std::mutex mutex_;
    std::filesystem::path folder_;
    std::atomic<size_t> count_ = ClipLimits().count;
    std::atomic<uint64_t> bytes_ = ClipLimits().bytes;
    std::optional<Clips> clips_;
    struct Searched {
        std::string text;     // whole, also of one that is apart
        std::wstring lowered; // the same in small letters
    };
    std::map<uint64_t, Searched> searched_;
    std::atomic<bool> looking_ = false;
};

// The content of a file of the history. Nothing for any other.
std::optional<std::string> readProtected(const std::filesystem::path& file);
bool isProtected(const std::filesystem::path& file);

// Reads the clipboard into the history, unless its owner does not want that or there is nothing to keep. When another
// program has it open, tries again for about half a second. False when nothing was recorded.
bool recordClipboard(ClipboardHistory& history, void* stop = nullptr);

// Records what is copied from now on, on a thread of its own that sleeps until Windows tells of something new.
class ClipboardRecorder {
public:
    explicit ClipboardRecorder(std::shared_ptr<ClipboardHistory> history);
    ~ClipboardRecorder();
    ClipboardRecorder(const ClipboardRecorder&) = delete;
    ClipboardRecorder& operator=(const ClipboardRecorder&) = delete;

private:
    std::shared_ptr<void> stop_; // an event
    std::thread thread_;
};

} // namespace launcher
