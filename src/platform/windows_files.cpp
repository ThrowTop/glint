#include "platform/windows_files.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <algorithm>
#include <deque>
#include <span>
#include <thread>
#include <utility>

namespace launcher {

struct FileSearch::Names {
    struct Entry {
        uint32_t parent = 0; // the entry of its folder; its own number for a root
        uint32_t name = 0;   // where it begins in the text
        uint16_t length = 0;
        bool folder = false;
        uint64_t size = 0;
        int64_t time = 0;
    };
    std::vector<Entry> entries;
    std::wstring text;  // all names, one after the other
    std::wstring lower; // the same in small letters

    std::wstring_view small(const Entry& entry) const {
        return std::wstring_view(lower).substr(entry.name, entry.length);
    }
    std::wstring path(uint32_t index) const {
        const Entry& entry = entries[index];
        const std::wstring_view name = std::wstring_view(text).substr(entry.name, entry.length);
        if (entry.parent == index)
            return std::wstring(name);
        std::wstring above = path(entry.parent);
        if (!above.ends_with(L'\\'))
            above += L'\\';
        return above.append(name);
    }
};

namespace {

bool leaveOut(const WIN32_FIND_DATAW& found, bool top) {
    const std::wstring_view name = found.cFileName;
    constexpr DWORD kinds = FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
    if (found.dwFileAttributes & kinds || name.starts_with(L'.') || name == L"node_modules" || name == L"__pycache__" ||
        name == L"CMakeFiles")
        return true;
    return top && (name == L"Windows" || name.starts_with(L"Program Files") || name == L"ProgramData");
}

std::vector<std::wstring> drives() {
    std::vector<std::wstring> all;
    const DWORD present = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::wstring drive = {static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        if (present >> i & 1 && GetDriveTypeW(drive.c_str()) == DRIVE_FIXED)
            all.push_back(drive);
    }
    return all;
}

int64_t seconds(FILETIME time) {
    const uint64_t ticks = static_cast<uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime;
    return static_cast<int64_t>(ticks / 10'000'000) - 11'644'473'600;
}

std::wstring smallLetters(std::wstring text) {
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

bool isLetter(wchar_t c) { return IsCharAlphaNumericW(c); }

} // namespace

std::shared_ptr<const FileSearch::Names> FileSearch::read(
    const std::vector<std::wstring>& folders, std::stop_token stop) {
    auto names = std::make_shared<Names>();
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::pair<uint32_t, std::wstring>> waiting;
    int busy = 0;
    const auto add = [&](uint32_t parent, std::wstring_view name, bool folder, uint64_t size, int64_t time) {
        const auto index = static_cast<uint32_t>(names->entries.size());
        names->entries.push_back({parent == UINT32_MAX ? index : parent, static_cast<uint32_t>(names->text.size()),
            static_cast<uint16_t>(name.size()), folder, size, time});
        names->text += name;
        return index;
    };
    for (const std::wstring& folder : folders)
        waiting.push_back({add(UINT32_MAX, folder, true, 0, 0), folder});

    const auto work = [&] {
        std::unique_lock lock(mutex);
        while (true) {
            wake.wait(lock, [&] { return !waiting.empty() || !busy; });
            if (waiting.empty() || stop.stop_requested())
                return;
            const auto [parent, path] = std::move(waiting.front());
            waiting.pop_front();
            ++busy;
            lock.unlock();
            std::vector<WIN32_FIND_DATAW> found(1);
            const std::wstring base = path.ends_with(L'\\') ? path : path + L'\\';
            const HANDLE search = FindFirstFileExW((base + L"*").c_str(), FindExInfoBasic, &found[0],
                FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (search != INVALID_HANDLE_VALUE) {
                do {
                    const std::wstring_view name = found.back().cFileName;
                    if (name != L"." && name != L"..")
                        found.emplace_back();
                } while (FindNextFileW(search, &found.back()));
                FindClose(search);
            }
            found.pop_back();
            lock.lock();
            for (const WIN32_FIND_DATAW& entry : found) {
                const bool folder = entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
                if (leaveOut(entry, path.size() == 3) && (folder || entry.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM))
                    continue;
                const uint64_t size = static_cast<uint64_t>(entry.nFileSizeHigh) << 32 | entry.nFileSizeLow;
                const uint32_t index = add(parent, entry.cFileName, folder, size, seconds(entry.ftLastWriteTime));
                if (folder)
                    waiting.push_back({index, base + entry.cFileName});
            }
            --busy;
            wake.notify_all();
        }
    };
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u); ++i)
            threads.emplace_back(work);
    }
    if (stop.stop_requested())
        return nullptr;
    names->lower = smallLetters(names->text);
    return names;
}

void FileSearch::forget() {
    const std::lock_guard lock(mutex_);
    names_.reset();
    reader_.request_stop();
}

std::vector<FoundFile> FileSearch::find(
    const std::string& text, const std::vector<std::string>& folders, size_t count, std::stop_token stop) {
    std::shared_ptr<const Names> names;
    {
        // Another search that comes while the names are read waits for them here.
        std::unique_lock lock(mutex_);
        ready_.wait(lock, stop, [&] { return !reading_; });
        if (stop.stop_requested())
            return {};
        if (!names_ || folders_ != folders) {
            std::vector<std::wstring> roots;
            for (const std::string& folder : folders)
                roots.push_back(toWide(folder));
            // Not given up when typing goes on: the next letter needs the names too.
            reader_ = std::stop_source();
            reading_ = true;
            lock.unlock();
            auto fresh = read(roots.empty() ? drives() : roots, reader_.get_token());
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
    if (!names || stop.stop_requested())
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

    std::vector<std::pair<int64_t, uint32_t>> found;
    int64_t newest = 0;
    for (const Names::Entry& entry : names->entries)
        newest = std::max(newest, entry.time);
    for (uint32_t i = 0; i < names->entries.size(); ++i) {
        const Names::Entry& entry = names->entries[i];
        const std::wstring_view name = names->small(entry);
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
            continue;
        if (!places.empty()) {
            const std::wstring path = smallLetters(names->path(i));
            if (!std::ranges::all_of(places, [&](const std::wstring& place) { return path.contains(place); }))
                continue;
        }
        if (words.empty()) {
            if (!entry.folder)
                found.push_back({entry.time, i});
            continue;
        }
        if (name == whole || (name.starts_with(whole) && name.find(L'.', whole.size()) == whole.size()))
            score += 100;
        score += entry.folder ? 15 : 0;
        score -= std::min<int64_t>(entry.length, 60) / 2;
        // What was changed lately is wanted more often.
        const int64_t days = std::max<int64_t>(newest - entry.time, 0) / 86400;
        score += days < 2 ? 25 : days < 14 ? 15 : days < 90 ? 8 : 0;
        found.push_back({score, i});
    }
    count = std::min(count, found.size());
    std::ranges::partial_sort(found, found.begin() + static_cast<ptrdiff_t>(count), std::ranges::greater());
    std::vector<FoundFile> files;
    for (const auto& [score, index] : std::span(found).first(count)) {
        const Names::Entry& entry = names->entries[index];
        files.push_back({toUtf8(names->path(index)), entry.folder, entry.size, entry.time});
    }
    return files;
}

} // namespace launcher
