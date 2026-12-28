#include "platform/windows_files.h"

#include "platform/windows_names.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <functional>
#include <map>
#include <mutex>
#include <ranges>
#include <set>
#include <thread>
#include <utility>

namespace launcher {

namespace {

// Whether the UTF-8 text ends with a letter or digit.
bool endsWithLetter(std::string_view text) {
    if (static_cast<uint8_t>(text.back()) < 128)
        return IsCharAlphaNumericA(text.back());
    size_t begin = text.size() - 1;
    while (begin && (text[begin] & 0xC0) == 0x80)
        --begin;
    const std::wstring last = toWide(text.substr(begin));
    return !last.empty() && IsCharAlphaNumericW(last.back());
}

// Such as of a drive that is gone. One that is still used is only read anew.
void removeOld(const std::filesystem::path& folder) {
    std::error_code error;
    const auto limit = std::filesystem::file_time_type::clock::now() - std::chrono::days(30);
    for (const auto& file : std::filesystem::directory_iterator(folder, error))
        if (file.path().extension() == ".names" && file.last_write_time(error) < limit && !error)
            std::filesystem::remove(file.path(), error);
}

} // namespace

FileSearch::FileSearch(std::filesystem::path cache) : cache_(std::move(cache)) {}

FileSearch::Names FileSearch::read(const std::vector<std::wstring>& folders, std::stop_token stop) {
    // A file still being written is waited for.
    saver_ = {};
    std::vector<ReadNames> all(folders.size());
    std::vector<std::filesystem::path> files(folders.size());
    {
        std::vector<std::jthread> threads;
        for (size_t i = 0; i < folders.size(); ++i) {
            if (!cache_.empty())
                files[i] = cache_ / std::format("{:016x}.names", std::hash<std::wstring>()(folders[i]));
            threads.emplace_back([&, i] { all[i] = readNames(folders[i], files[i], stop); });
        }
    }
    Names names;
    std::vector<std::pair<std::filesystem::path, std::shared_ptr<const FileNames>>> save;
    for (size_t i = 0; i < all.size(); ++i) {
        if (!all[i].names)
            return {};
        names.push_back(all[i].names);
        if (all[i].save && !files[i].empty())
            save.emplace_back(files[i], all[i].names);
    }
    // The answer does not wait for it.
    if (!save.empty())
        saver_ = std::jthread([save = std::move(save), folder = cache_] {
            for (const auto& [file, names] : save)
                saveNames(file, *names);
            removeOld(folder);
        });
    return names;
}

void FileSearch::forget() {
    const std::lock_guard lock(mutex_);
    names_.clear();
    reader_.request_stop();
}

std::vector<FoundFile> FileSearch::find(
    const std::string& text, const std::vector<std::string>& folders, size_t count, std::stop_token stop,
    const UsedFiles& used, FileKind kind) {
    Names names;
    {
        // Another search that comes while the names are read waits for them here.
        std::unique_lock lock(mutex_);
        ready_.wait(lock, stop, [&] { return !reading_; });
        if (stop.stop_requested())
            return {};
        if (names_.empty() || folders_ != folders) {
            std::vector<std::wstring> roots;
            for (const std::string& folder : folders)
                roots.push_back(toWide(folder));
            // Not given up when typing goes on: the next letter needs the names too.
            reader_ = std::stop_source();
            reading_ = true;
            lock.unlock();
            auto fresh = read(roots.empty() ? fixedDrives() : roots, reader_.get_token());
            lock.lock();
            reading_ = false;
            ready_.notify_all();
            if (reader_.stop_requested())
                return {};
            names_ = std::move(fresh);
            folders_ = folders;
        }
        names = names_;
    }
    if (names.empty() || stop.stop_requested())
        return {};

    std::vector<std::string> words, places;
    const std::string wanted = toUtf8(smallLetters(toWide(text)));
    for (size_t begin = 0; begin < wanted.size();) {
        const size_t end = std::min(wanted.find(' ', begin), wanted.size());
        if (end > begin) {
            std::string word = wanted.substr(begin, end - begin);
            std::ranges::replace(word, '/', '\\');
            (word.contains('\\') ? places : words).push_back(std::move(word));
        }
        begin = end + 1;
    }
    const std::string whole = words.empty() ? "" : wanted;

    std::map<std::string, int64_t> usedPaths;
    std::set<std::string, std::less<>> usedNames; // to put together the path of few
    for (const auto& [path, more] : used) {
        const std::string small = toUtf8(smallLetters(toWide(path)));
        usedNames.insert(small.substr(small.rfind('\\') + 1));
        usedPaths[small] = more;
    }

    struct Match {
        int64_t score = 0;
        const FileNames* names = nullptr;
        uint32_t index = 0;
    };
    // Only as many as are wanted, the worst of them in front: a letter or two can match a million files.
    std::vector<Match> found;
    const auto keep = [&](const Match& match) {
        if (!count || (found.size() == count && match.score <= found.front().score))
            return;
        if (found.size() == count) {
            std::ranges::pop_heap(found, std::ranges::greater(), &Match::score);
            found.pop_back();
        }
        found.push_back(match);
        std::ranges::push_heap(found, std::ranges::greater(), &Match::score);
    };
    uint32_t newest = 0;
    for (const auto& drive : names)
        for (const FileNames::Entry& entry : drive->entries)
            newest = std::max(newest, entry.time);
    const auto look = [&](const FileNames& drive, uint32_t i) {
        const FileNames::Entry& entry = drive.entries[i];
        if (kind != FileKind::all && (entry.folder != 0) != (kind == FileKind::folders))
            return;
        const std::string_view name = drive.small(entry);
        int64_t score = 0;
        bool all = true;
        for (const std::string& word : words) {
            const size_t at = name.find(word);
            if (at == std::string_view::npos) {
                all = false;
                break;
            }
            score += at == 0 ? 60 : !endsWithLetter(name.substr(0, at)) ? 40 : 0;
        }
        if (!all)
            return;
        if (!places.empty()) {
            const std::string path = drive.path(i, true);
            if (!std::ranges::all_of(places, [&](const std::string& place) { return path.contains(place); }))
                return;
        }
        if (words.empty()) {
            if (!entry.folder || kind == FileKind::folders)
                keep({entry.time, &drive, i});
            return;
        }
        if (name == whole || (name.starts_with(whole) && name.find('.', whole.size()) == whole.size()))
            score += 100;
        score += entry.folder ? 15 : 0;
        // Letters, not bytes.
        score -= std::min<int64_t>(std::ranges::count_if(name, [](char c) { return (c & 0xC0) != 0x80; }), 60) / 2;
        // What was changed lately is wanted more often.
        const uint32_t days = (newest - entry.time) / 86400;
        score += days < 2 ? 25 : days < 14 ? 15 : days < 90 ? 8 : 0;
        if (!usedNames.empty() && usedNames.contains(name)) {
            if (const auto known = usedPaths.find(drive.path(i, true)); known != usedPaths.end())
                score += known->second;
        }
        keep({score, &drive, i});
    };
    for (const auto& drive : names)
        for (uint32_t i = 0; i < drive->entries.size(); ++i)
            look(*drive, i);
    std::ranges::sort_heap(found, std::ranges::greater(), &Match::score);
    std::vector<FoundFile> files;
    for (const Match& match : found) {
        const FileNames::Entry& entry = match.names->entries[match.index];
        files.push_back({match.names->path(match.index), entry.folder != 0, entry.folder ? 0 : entry.size, entry.time});
    }
    return files;
}

std::vector<uint64_t> folderSizes(const std::vector<std::string>& folders, std::stop_token stop) {
    struct Folder {
        std::wstring path;
        size_t whose = 0;
    };
    std::vector<std::atomic<uint64_t>> sizes(folders.size());
    std::vector<Folder> open; // the last first, so that they stay few
    for (size_t i = 0; i < folders.size(); ++i) {
        std::wstring path = toWide(folders[i]);
        std::ranges::replace(path, L'/', L'\\');
        while (path.ends_with(L'\\'))
            path.pop_back();
        // One that is itself a link has nothing of its own.
        WIN32_FIND_DATAW its;
        if (const HANDLE search = FindFirstFileExW(path.c_str(), FindExInfoBasic, &its, FindExSearchNameMatch, nullptr, 0);
            search != INVALID_HANDLE_VALUE) {
            FindClose(search);
            if (its.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT && IsReparseTagNameSurrogate(its.dwReserved0))
                continue;
        }
        // Otherwise long paths are not found.
        open.push_back({path.size() > 1 && path[1] == L':' ? L"\\\\?\\" + path : path, i});
    }
    std::mutex mutex;
    std::condition_variable_any wake;
    size_t busy = 0;
    const auto work = [&] {
        std::unique_lock lock(mutex);
        while (true) {
            wake.wait(lock, stop, [&] { return !open.empty() || !busy; });
            if (stop.stop_requested() || open.empty())
                return;
            const Folder folder = std::move(open.back());
            open.pop_back();
            ++busy;
            lock.unlock();
            uint64_t size = 0;
            std::vector<Folder> below;
            WIN32_FIND_DATAW found;
            const HANDLE search = FindFirstFileExW((folder.path + L"\\*").c_str(), FindExInfoBasic, &found,
                FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (search != INVALID_HANDLE_VALUE) {
                do {
                    const bool link = found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT && IsReparseTagNameSurrogate(found.dwReserved0);
                    if (link || found.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))
                        continue;
                    if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                        size += uint64_t(found.nFileSizeHigh) << 32 | found.nFileSizeLow;
                    else if (const std::wstring_view name = found.cFileName; name != L"." && name != L"..")
                        below.push_back({std::format(L"{}\\{}", folder.path, name), folder.whose});
                } while (!stop.stop_requested() && FindNextFileW(search, &found));
                FindClose(search);
            }
            sizes[folder.whose] += size;
            lock.lock();
            open.append_range(below | std::views::as_rvalue);
            --busy;
            wake.notify_all();
        }
    };
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u); ++i)
            threads.emplace_back(work);
    }
    return {sizes.begin(), sizes.end()};
}

} // namespace launcher
