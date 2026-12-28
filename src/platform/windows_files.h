#pragma once

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace launcher {

struct FileNames;

struct FoundFile {
    std::string path;
    bool folder = false;
    uint64_t size = 0;
    int64_t time = 0; // of the last change, in seconds since 1970
};

enum class FileKind { all, files, folders };

// Files that were chosen before, with what that adds to their place.
using UsedFiles = std::vector<std::pair<std::string, int64_t>>;

// Finds files by name. The names are in memory from the first search until it is told to forget. With a cache folder they
// also stay on the disk, and only folders that changed since are read again: nothing has to watch the drives.
class FileSearch {
public:
    explicit FileSearch(std::filesystem::path cache = {});
    // The best first. Every word has to be in the name, or in the path where it has a "\". Without folders all drives,
    // without what Windows and programs keep for themselves. Of the one that is newest when there is no text.
    std::vector<FoundFile> find(
        const std::string& text, const std::vector<std::string>& folders, size_t count, std::stop_token stop,
        const UsedFiles& used = {}, FileKind kind = FileKind::all);
    // Does not wait: a search that is still reading the names gives up.
    void forget();

private:
    using Names = std::vector<std::shared_ptr<const FileNames>>; // one for each drive or folder
    Names read(const std::vector<std::wstring>& folders, std::stop_token stop);

    std::mutex mutex_;
    std::condition_variable_any ready_;
    bool reading_ = false;
    std::stop_source reader_;
    std::vector<std::string> folders_;
    Names names_;
    const std::filesystem::path cache_;
    std::jthread saver_; // only used by the one that reads
};

// How many bytes the files in each folder and all below it have, on this PC. What only links elsewhere, or is only in the
// cloud, does not count. Uses several threads.
std::vector<uint64_t> folderSizes(const std::vector<std::string>& folders, std::stop_token stop);

} // namespace launcher
