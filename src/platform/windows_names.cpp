#include "platform/windows_names.h"

#include "core/store.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <compressapi.h>
#include <winioctl.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace launcher {
namespace {

// Another one when the form of the file or what is left out changes.
constexpr std::string_view header = "launcher files 2\n";
constexpr uint32_t none = UINT32_MAX;
constexpr size_t longest = (1 << 15) - 1; // name, in bytes
// So the file stays below some tens of megabytes.
constexpr size_t mostEntries = 3'000'000;
// The journal is 32 MB on most drives. The file is written anew when this much of it had to be read.
constexpr int64_t farBehind = 8 << 20;
// Also when so many had to be read again.
constexpr size_t manyFolders = 500;

struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE value) : value(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() {
        if (*this)
            CloseHandle(value);
    }
    explicit operator bool() const { return value != INVALID_HANDLE_VALUE; }
};

struct Found {
    std::wstring name;
    bool folder = false;
    uint64_t size = 0;
    int64_t time = 0;
};

bool leaveOut(std::wstring_view name, DWORD attributes, bool top) {
    constexpr DWORD kinds = FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
    if (attributes & kinds || name.starts_with(L'.') || name == L"node_modules" || name == L"__pycache__" ||
        name == L"CMakeFiles")
        return true;
    return top && (name == L"Windows" || name.starts_with(L"Program Files") || name == L"ProgramData");
}

HANDLE openFolder(const std::wstring& path, DWORD access) {
    return CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
}

uint32_t shortTime(int64_t time) { return static_cast<uint32_t>(std::clamp<int64_t>(time, 0, UINT32_MAX)); }

int64_t seconds(int64_t ticks) { return ticks / 10'000'000 - 11'644'473'600; }

bool isDrive(std::wstring_view path) { return path.size() == 3; }

// Also gives the time of the folder itself when that is wanted.
std::vector<Found> list(HANDLE opened, bool top, int64_t* time = nullptr) {
    std::vector<Found> all;
    const Handle folder(opened);
    if (!folder)
        return all;
    FILE_BASIC_INFO about{};
    if (time && GetFileInformationByHandleEx(folder.value, FileBasicInfo, &about, sizeof(about)))
        *time = seconds(about.LastWriteTime.QuadPart);
    alignas(8) thread_local char buffer[64 * 1024];
    while (GetFileInformationByHandleEx(folder.value, FileIdBothDirectoryInfo, buffer, sizeof(buffer))) {
        for (const char* at = buffer;;) {
            const auto& entry = *reinterpret_cast<const FILE_ID_BOTH_DIR_INFO*>(at);
            const std::wstring_view name(entry.FileName, entry.FileNameLength / sizeof(wchar_t));
            const bool inside = entry.FileAttributes & FILE_ATTRIBUTE_DIRECTORY;
            if (name != L"." && name != L".." &&
                !(leaveOut(name, entry.FileAttributes, top) &&
                    (inside || entry.FileAttributes & FILE_ATTRIBUTE_SYSTEM)))
                all.push_back({std::wstring(name), inside,
                    static_cast<uint64_t>(inside ? entry.FileId.QuadPart : entry.EndOfFile.QuadPart),
                    seconds(entry.LastWriteTime.QuadPart)});
            if (!entry.NextEntryOffset)
                break;
            at += entry.NextEntryOffset;
        }
    }
    return all;
}

uint64_t folderNumber(const std::wstring& path) {
    const Handle folder(openFolder(path, FILE_READ_ATTRIBUTES));
    BY_HANDLE_FILE_INFORMATION about{};
    if (!folder || !GetFileInformationByHandle(folder.value, &about))
        return 0;
    return static_cast<uint64_t>(about.nFileIndexHigh) << 32 | about.nFileIndexLow;
}

// What NTFS writes down about every change. Without administrator rights it tells the folder, not the name.
class Journal {
public:
    explicit Journal(const std::wstring& root) : volume_(open(root)) {
        USN_JOURNAL_DATA_V0 about{};
        DWORD size = 0;
        if (volume_ && DeviceIoControl(volume_.value, FSCTL_QUERY_USN_JOURNAL, nullptr, 0, &about, sizeof(about), &size, nullptr)) {
            id = about.UsnJournalID;
            next = about.NextUsn;
        }
    }

    // The folders in which something changed. None at all when the journal does not reach back that far.
    std::optional<std::unordered_set<uint64_t>> since(int64_t start) const {
        std::unordered_set<uint64_t> folders;
        READ_USN_JOURNAL_DATA_V1 wanted{.StartUsn = start, .ReasonMask = ~DWORD(0), .UsnJournalID = id, .MinMajorVersion = 2,
            .MaxMajorVersion = 2};
        std::vector<uint64_t> buffer(32 * 1024);
        const char* bytes = reinterpret_cast<const char*>(buffer.data());
        while (wanted.StartUsn < next) {
            DWORD size = 0;
            if (!DeviceIoControl(volume_.value, FSCTL_READ_UNPRIVILEGED_USN_JOURNAL, &wanted, sizeof(wanted), buffer.data(),
                    static_cast<DWORD>(buffer.size() * sizeof(uint64_t)), &size, nullptr) ||
                size < sizeof(USN))
                return std::nullopt;
            uint64_t last = 0;
            for (DWORD at = sizeof(USN); at < size;) {
                const auto& record = *reinterpret_cast<const USN_RECORD_V2*>(bytes + at);
                if (record.ParentFileReferenceNumber != last)
                    folders.insert(last = record.ParentFileReferenceNumber);
                at += record.RecordLength;
            }
            const USN reached = *reinterpret_cast<const USN*>(bytes);
            if (reached <= wanted.StartUsn)
                break;
            wanted.StartUsn = reached;
        }
        return folders;
    }

    uint64_t id = 0;
    int64_t next = 0;

private:
    static HANDLE open(const std::wstring& root) {
        wchar_t place[MAX_PATH] = {}, volume[MAX_PATH] = {};
        if (!GetVolumePathNameW(root.c_str(), place, MAX_PATH) || !GetVolumeNameForVolumeMountPointW(place, volume, MAX_PATH))
            return INVALID_HANDLE_VALUE;
        std::wstring name = volume;
        name.pop_back(); // with the "\" it is the folder at its top
        return openFolder(name, FILE_TRAVERSE | SYNCHRONIZE);
    }

    Handle volume_;
};

void eachAtOnce(auto work) {
    std::vector<std::jthread> threads;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u); ++i)
        threads.emplace_back(work);
}

using Waiting = std::deque<std::pair<uint32_t, std::wstring>>;

// Reads the folders and everything below them. Returns how many there were.
size_t readBelow(FileNames& names, Waiting waiting, std::stop_token stop) {
    if (waiting.empty())
        return 0;
    std::mutex mutex;
    std::condition_variable wake;
    int busy = 0;
    size_t count = 0;
    eachAtOnce([&] {
        std::unique_lock lock(mutex);
        while (true) {
            wake.wait(lock, [&] { return !waiting.empty() || !busy; });
            if (waiting.empty() || stop.stop_requested())
                return;
            const auto [parent, path] = std::move(waiting.front());
            waiting.pop_front();
            ++busy;
            ++count;
            lock.unlock();
            const std::vector<Found> found = list(openFolder(path, FILE_LIST_DIRECTORY), isDrive(path));
            const std::wstring base = path.ends_with(L'\\') ? path : path + L'\\';
            lock.lock();
            for (const Found& entry : found) {
                const uint32_t index = names.add(parent, entry.name, entry.folder, entry.size, entry.time);
                if (entry.folder)
                    waiting.push_back({index, base + entry.name});
            }
            --busy;
            wake.notify_all();
        }
    });
    return count;
}

// The same names with these folders read anew.
std::shared_ptr<FileNames> renew(
    const FileNames& old, const std::vector<uint32_t>& changed, size_t& folders, std::stop_token stop) {
    std::vector<std::vector<Found>> found(changed.size());
    std::vector<int64_t> times(changed.size());
    std::atomic<size_t> following = 0;
    // By number, because a folder above can have another name now. One that is gone has nothing in it.
    const std::wstring root = toWide(old.path(0));
    const Handle drive(openFolder(root, FILE_READ_ATTRIBUTES));
    const auto open = [&](uint64_t number) {
        FILE_ID_DESCRIPTOR id{.dwSize = sizeof(id), .Type = FileIdType};
        id.FileId.QuadPart = static_cast<int64_t>(number);
        return OpenFileById(drive.value, &id, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            FILE_FLAG_BACKUP_SEMANTICS);
    };
    eachAtOnce([&] {
        for (size_t i; (i = following++) < changed.size() && !stop.stop_requested();)
            found[i] = list(open(old.entries[changed[i]].size), !changed[i] && isDrive(root), &times[i]);
    });
    if (stop.stop_requested())
        return nullptr;

    std::unordered_map<uint32_t, size_t> place; // in found, by the old entry
    std::unordered_map<uint64_t, Found*> still; // the folders in them, by number
    for (size_t i = 0; i < changed.size(); ++i) {
        place[changed[i]] = i;
        for (Found& entry : found[i])
            if (entry.folder)
                still[entry.size] = &entry;
    }

    auto names = std::make_shared<FileNames>();
    names->entries.reserve(old.entries.size() + 1000);
    names->text.reserve(old.text.size() + 40'000);
    std::vector<uint32_t> now(old.entries.size(), none);
    for (uint32_t i = 0; i < old.entries.size(); ++i) {
        const FileNames::Entry& entry = old.entries[i];
        if (entry.parent == i) {
            now[i] = names->add(std::nullopt, old, entry);
            continue;
        }
        if (now[entry.parent] == none)
            continue;
        const auto parent = place.empty() || !old.entries[entry.parent].folder ? place.end() : place.find(entry.parent);
        if (parent == place.end()) {
            now[i] = names->add(now[entry.parent], old, entry);
            continue;
        }
        // Its files are added below. A folder that is still there keeps what it has, also with another name.
        if (!entry.folder)
            continue;
        std::vector<Found>& here = found[parent->second];
        const auto same = still.find(entry.size);
        if (same == still.end() || same->second < here.data() || same->second >= here.data() + here.size())
            continue;
        now[i] = names->add(now[entry.parent], same->second->name, true, entry.size, same->second->time);
        still.erase(same);
    }
    Waiting fresh;
    for (size_t i = 0; i < changed.size(); ++i) {
        const uint32_t parent = now[changed[i]];
        if (parent == none)
            continue;
        if (times[i] && names->entries[parent].parent != parent)
            names->entries[parent].time = shortTime(times[i]);
        for (const Found& entry : found[i]) {
            if (entry.folder && !still.contains(entry.size))
                continue;
            const uint32_t index = names->add(parent, entry.name, entry.folder, entry.size, entry.time);
            if (entry.folder)
                fresh.push_back({index, toWide(names->path(index))});
        }
    }
    folders = changed.size() + readBelow(*names, std::move(fresh), stop);
    return names;
}

void append(std::string& content, uint64_t number) {
    for (; number >= 128; number >>= 7)
        content += static_cast<char>(number | 128);
    content += static_cast<char>(number);
}

std::optional<uint64_t> number(std::string_view& rest) {
    uint64_t value = 0;
    for (int shift = 0; shift < 64 && !rest.empty(); shift += 7) {
        const auto byte = static_cast<uint8_t>(rest.front());
        rest.remove_prefix(1);
        value |= static_cast<uint64_t>(byte & 127) << shift;
        if (byte < 128)
            return value;
    }
    return std::nullopt;
}

std::shared_ptr<FileNames> load(const std::filesystem::path& file) {
    const std::optional<std::string> packed = readFile(file);
    if (!packed || !packed->starts_with(header))
        return nullptr;
    DECOMPRESSOR_HANDLE unpacker = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &unpacker))
        return nullptr;
    const std::string_view body = std::string_view(*packed).substr(header.size());
    SIZE_T size = 0;
    Decompress(unpacker, body.data(), body.size(), nullptr, 0, &size);
    std::string content;
    bool good = GetLastError() == ERROR_INSUFFICIENT_BUFFER && size < (size_t(1) << 30);
    if (good) {
        content.resize(size);
        good = Decompress(unpacker, body.data(), body.size(), content.data(), content.size(), &size);
    }
    CloseDecompressor(unpacker);
    if (!good)
        return nullptr;

    std::string_view rest = content;
    auto names = std::make_shared<FileNames>();
    const auto journal = number(rest), next = number(rest), count = number(rest), letters = number(rest);
    if (!letters || *count > mostEntries || *letters > rest.size())
        return nullptr;
    names->journal = *journal;
    names->next = static_cast<int64_t>(*next);
    names->text = rest.substr(0, *letters);
    rest.remove_prefix(*letters);
    names->entries.reserve(*count);
    uint64_t at = 0;
    for (uint32_t i = 0; i < *count; ++i) {
        const auto above = number(rest), length = number(rest), small = number(rest), size = number(rest), time = number(rest);
        // The lowest bit of the length tells a folder.
        if (!time || *above > i || (!*above && i) || *length >> 1 > longest || *small > longest || *time > UINT32_MAX ||
            at + (*length >> 1) + *small > *letters)
            return nullptr;
        names->entries.push_back({.size = *size, .parent = i - static_cast<uint32_t>(*above), .name = static_cast<uint32_t>(at),
            .time = static_cast<uint32_t>(*time), .length = static_cast<uint32_t>(*length >> 1), .small = static_cast<uint32_t>(*small),
            .folder = static_cast<uint32_t>(*length & 1)});
        at += (*length >> 1) + *small;
    }
    return names->entries.empty() ? nullptr : names;
}

} // namespace

std::string FileNames::path(uint32_t index, bool inSmall) const {
    const Entry& entry = entries[index];
    const std::string_view own = inSmall ? small(entry) : name(entry);
    if (entry.parent == index)
        return std::string(own);
    std::string above = path(entry.parent, inSmall);
    if (!above.ends_with('\\'))
        above += '\\';
    return above.append(own);
}

uint32_t FileNames::add(std::optional<uint32_t> parent, std::wstring_view name, bool folder, uint64_t size, int64_t time) {
    const auto index = static_cast<uint32_t>(entries.size());
    const size_t begin = text.size();
    size_t length = name.size(), small = 0;
    if (std::ranges::all_of(name, [](wchar_t c) { return c < 128; })) {
        length = std::min(length, longest);
        const auto letters = name.substr(0, length);
        for (const wchar_t c : letters)
            text += static_cast<char>(c);
        if (std::ranges::any_of(letters, [](wchar_t c) { return c >= 'A' && c <= 'Z'; })) {
            for (const wchar_t c : letters)
                text += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            small = length;
        }
    } else {
        const std::string own = toUtf8(name).substr(0, longest), lower = toUtf8(smallLetters(std::wstring(name))).substr(0, longest);
        length = own.size();
        text += own;
        if (lower != own) {
            text += lower;
            small = lower.size();
        }
    }
    entries.push_back({.size = size, .parent = parent.value_or(index), .name = static_cast<uint32_t>(begin), .time = shortTime(time),
        .length = static_cast<uint32_t>(length), .small = static_cast<uint32_t>(small), .folder = folder});
    return index;
}

uint32_t FileNames::add(std::optional<uint32_t> parent, const FileNames& from, const Entry& entry) {
    const auto index = static_cast<uint32_t>(entries.size());
    entries.push_back(entry);
    entries.back().parent = parent.value_or(index);
    entries.back().name = static_cast<uint32_t>(text.size());
    text.append(from.text, entry.name, size_t(entry.length) + entry.small);
    return index;
}

std::vector<std::wstring> fixedDrives() {
    std::vector<std::wstring> all;
    const DWORD present = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::wstring drive = {static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        if (present >> i & 1 && GetDriveTypeW(drive.c_str()) == DRIVE_FIXED)
            all.push_back(drive);
    }
    return all;
}

std::wstring smallLetters(std::wstring text) {
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

ReadNames readNames(const std::wstring& root, const std::filesystem::path& file, std::stop_token stop) {
    // Asked before anything is read: what changes meanwhile is read again the next time.
    const Journal journal(root);
    const uint64_t top = folderNumber(root);
    ReadNames result;
    std::shared_ptr<FileNames> names = file.empty() || !journal.id || !top ? nullptr : load(file);
    if (names && names->journal == journal.id && names->next <= journal.next && names->entries[0].size == top &&
        names->name(names->entries[0]) == toUtf8(root)) {
        if (const auto folders = journal.since(names->next)) {
            result.save = journal.next - names->next > farBehind;
            std::vector<uint32_t> changed;
            for (uint32_t i = 0; i < names->entries.size(); ++i)
                if (names->entries[i].folder && folders->contains(names->entries[i].size))
                    changed.push_back(i);
            if (!changed.empty())
                names = renew(*names, changed, result.folders, stop);
            result.save = result.save || result.folders > manyFolders;
        } else {
            names = nullptr;
        }
    } else {
        names = nullptr;
    }
    if (!names && !stop.stop_requested()) {
        names = std::make_shared<FileNames>();
        const uint32_t first = names->add(std::nullopt, root, true, top, 0);
        result.folders = readBelow(*names, {{first, root}}, stop);
        result.save = true;
        // They have grown step by step, up to half more than is used.
        names->entries.shrink_to_fit();
        names->text.shrink_to_fit();
    }
    if (stop.stop_requested())
        return {};
    names->journal = journal.id;
    names->next = journal.next;
    result.names = std::move(names);
    return result;
}

bool saveNames(const std::filesystem::path& file, const FileNames& names) {
    if (!names.journal || names.entries.size() > mostEntries)
        return false;
    std::string content;
    content.reserve(names.text.size() + names.entries.size() * 13);
    append(content, names.journal);
    append(content, static_cast<uint64_t>(names.next));
    append(content, names.entries.size());
    append(content, names.text.size());
    content += names.text;
    for (uint32_t i = 0; i < names.entries.size(); ++i) {
        const FileNames::Entry& entry = names.entries[i];
        append(content, i - entry.parent);
        append(content, uint64_t(entry.length) << 1 | entry.folder);
        append(content, entry.small);
        append(content, entry.size);
        append(content, entry.time);
    }
    COMPRESSOR_HANDLE packer = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &packer))
        return false;
    SIZE_T size = 0;
    Compress(packer, content.data(), content.size(), nullptr, 0, &size);
    std::string packed(header);
    packed.resize(header.size() + size);
    const bool good = Compress(packer, content.data(), content.size(), packed.data() + header.size(), size, &size);
    CloseCompressor(packer);
    packed.resize(header.size() + size);
    return good && replaceFile(file, packed);
}

} // namespace launcher
