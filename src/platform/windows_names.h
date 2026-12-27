#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// The names of all files below one folder, usually a drive, without what Windows and programs keep for themselves.
// Tight, because a PC can have millions of them.
struct FileNames {
    struct Entry {
        uint64_t size = 0;   // of a folder: the number the drive has for it
        uint32_t parent = 0; // the entry of its folder, which comes before it; its own number for the root
        uint32_t name = 0;   // where it begins in the text
        uint32_t time = 0;   // of the last change, in seconds since 1970
        uint32_t length : 15 = 0;
        uint32_t small : 15 = 0; // the length in small letters; none when that is the same text
        uint32_t folder : 1 = 0;
    };
    std::vector<Entry> entries;
    std::string text; // all names in UTF-8, one after the other, each with its small letters behind it when they differ

    // Which changes of the drive are in here already. No journal: the drive has none, so nothing can be brought up to date.
    uint64_t journal = 0;
    int64_t next = 0;

    std::string_view name(const Entry& entry) const { return std::string_view(text).substr(entry.name, entry.length); }
    std::string_view small(const Entry& entry) const {
        return entry.small ? std::string_view(text).substr(size_t(entry.name) + entry.length, entry.small) : name(entry);
    }
    std::string path(uint32_t index, bool small = false) const;
    // Without a parent it is the root.
    uint32_t add(std::optional<uint32_t> parent, std::wstring_view name, bool folder, uint64_t size, int64_t time);
    // One of another list, as it is there.
    uint32_t add(std::optional<uint32_t> parent, const FileNames& from, const Entry& entry);
};

std::vector<std::wstring> fixedDrives();
std::wstring smallLetters(std::wstring text);

struct ReadNames {
    std::shared_ptr<const FileNames> names; // none when it was stopped
    bool save = false;                      // the file is missing or far behind
    size_t folders = 0;                     // how many were read from the drive
};

// With a file that saveNames wrote, only the folders that changed since are read: NTFS keeps a journal of them by itself.
// Everything is read when there is no such file or the journal does not reach back that far.
ReadNames readNames(const std::wstring& root, const std::filesystem::path& file, std::stop_token stop);
// Nothing is written when the names cannot be brought up to date later, or are too many.
bool saveNames(const std::filesystem::path& file, const FileNames& names);

} // namespace launcher
