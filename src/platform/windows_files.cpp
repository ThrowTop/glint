#include "platform/windows_files.h"

#include "platform/windows_names.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <span>
#include <thread>
#include <utility>

namespace launcher {

namespace {

bool isLetter(wchar_t c) { return IsCharAlphaNumericW(c); }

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
    const UsedFiles& used) {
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

    std::vector<std::wstring> words, places;
    const std::wstring wanted = smallLetters(toWide(text));
    for (size_t begin = 0; begin < wanted.size();) {
        const size_t end = std::min(wanted.find(L' ', begin), wanted.size());
        if (end > begin) {
            std::wstring word = wanted.substr(begin, end - begin);
            std::ranges::replace(word, L'/', L'\\');
            (word.contains(L'\\') ? places : words).push_back(std::move(word));
        }
        begin = end + 1;
    }
    const std::wstring whole = words.empty() ? L"" : wanted;

    std::map<std::wstring, int64_t> usedPaths;
    std::set<std::wstring, std::less<>> usedNames; // to put together the path of few
    for (const auto& [path, more] : used) {
        const std::wstring small = smallLetters(toWide(path));
        usedNames.insert(small.substr(small.rfind(L'\\') + 1));
        usedPaths[small] = more;
    }

    struct Match {
        int64_t score = 0;
        const FileNames* names = nullptr;
        uint32_t index = 0;
    };
    std::vector<Match> found;
    int64_t newest = 0;
    for (const auto& drive : names)
        for (const FileNames::Entry& entry : drive->entries)
            newest = std::max(newest, entry.time);
    const auto look = [&](const FileNames& drive, uint32_t i) {
        const FileNames::Entry& entry = drive.entries[i];
        const std::wstring_view name = drive.small(entry);
        int64_t score = 0;
        bool all = true;
        for (const std::wstring& word : words) {
            const size_t at = name.find(word);
            if (at == std::wstring_view::npos) {
                all = false;
                break;
            }
            score += at == 0 ? 60 : !isLetter(name[at - 1]) ? 40 : 0;
        }
        if (!all)
            return;
        if (!places.empty()) {
            const std::wstring path = smallLetters(drive.path(i));
            if (!std::ranges::all_of(places, [&](const std::wstring& place) { return path.contains(place); }))
                return;
        }
        if (words.empty()) {
            if (!entry.folder)
                found.push_back({entry.time, &drive, i});
            return;
        }
        if (name == whole || (name.starts_with(whole) && name.find(L'.', whole.size()) == whole.size()))
            score += 100;
        score += entry.folder ? 15 : 0;
        score -= std::min<int64_t>(entry.length, 60) / 2;
        // What was changed lately is wanted more often.
        const int64_t days = std::max<int64_t>(newest - entry.time, 0) / 86400;
        score += days < 2 ? 25 : days < 14 ? 15 : days < 90 ? 8 : 0;
        if (!usedNames.empty() && usedNames.contains(name)) {
            if (const auto known = usedPaths.find(smallLetters(drive.path(i))); known != usedPaths.end())
                score += known->second;
        }
        found.push_back({score, &drive, i});
    };
    for (const auto& drive : names)
        for (uint32_t i = 0; i < drive->entries.size(); ++i)
            look(*drive, i);
    count = std::min(count, found.size());
    std::ranges::partial_sort(found, found.begin() + static_cast<ptrdiff_t>(count), std::ranges::greater(), &Match::score);
    std::vector<FoundFile> files;
    for (const Match& match : std::span(found).first(count)) {
        const FileNames::Entry& entry = match.names->entries[match.index];
        files.push_back({toUtf8(match.names->path(match.index)), entry.folder, entry.folder ? 0 : entry.size, entry.time});
    }
    return files;
}

} // namespace launcher
