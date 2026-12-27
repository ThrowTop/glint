#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <vector>

namespace launcher {

struct FoundFile {
    std::string path;
    bool folder = false;
    uint64_t size = 0;
    int64_t time = 0; // of the last change, in seconds since 1970
};

// Finds files by name. It reads all names from the disk at the first search, which takes under a second for some hundred
// thousand files, and keeps them until it is told to forget: so nothing has to watch the disk or keep an index.
class FileSearch {
public:
    // The best first. Every word has to be in the name, or in the path where it has a "\". Without folders all drives,
    // without what Windows and programs keep for themselves. Of the one that is newest when there is no text.
    std::vector<FoundFile> find(
        const std::string& text, const std::vector<std::string>& folders, size_t count, std::stop_token stop);
    // Does not wait: a search that is still reading the names gives up.
    void forget();

private:
    struct Names;
    static std::shared_ptr<const Names> read(const std::vector<std::wstring>& folders, std::stop_token stop);

    std::mutex mutex_;
    std::condition_variable_any ready_;
    bool reading_ = false;
    std::stop_source reader_;
    std::vector<std::string> folders_;
    std::shared_ptr<const Names> names_;
};

} // namespace launcher
