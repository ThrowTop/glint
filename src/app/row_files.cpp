#include "app/row_files.h"

#include "core/icon_store.h"
#include "platform/windows_actions.h"
#include "platform/windows_icons.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

using namespace aui;

namespace launcher {
namespace {

constexpr int pictureSize = 160;                     // pixels of the longer side
constexpr uint64_t largestPicture = 64 * 1024 * 1024; // bytes of a file that is read for that

// Not one that is only in the cloud: reading it would fetch it.
bool canRead(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    constexpr DWORD away = FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_DIRECTORY;
    return GetFileAttributesExW(toWide(path).c_str(), GetFileExInfoStandard, &data) && !(data.dwFileAttributes & away) &&
           (uint64_t(data.nFileSizeHigh) << 32 | data.nFileSizeLow) <= largestPicture;
}

} // namespace

struct RowFiles::Work {
    struct Wanted {
        std::string key;
        std::vector<std::string> paths;
    };
    struct Read {
        std::string key;
        size_t missing = 0;
        std::optional<IconPixels> icon;
        CGImage image;
    };
    std::mutex mutex;
    std::map<std::wstring, std::deque<Wanted>> wanted; // by drive or server; one that is in the map has its thread
    std::vector<Read> done;
    uint64_t opening = 0; // what was asked for before the panel closed is not wanted any more
    bool told = false;
    RowFiles* owner = nullptr; // for the main thread only
};

RowFiles::RowFiles(std::function<void()> changed) : changed_(std::move(changed)), work_(std::make_shared<Work>()) {
    work_->owner = this;
}

RowFiles::~RowFiles() {
    closed();
    work_->owner = nullptr;
}

bool RowFiles::isPicture(const std::string& path) {
    std::string ending = path.substr(std::min(path.rfind('.'), path.size()));
    for (char& c : ending)
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    for (const std::string_view known : {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp", ".heic", ".tif", ".tiff"}) {
        if (ending == known)
            return true;
    }
    return false;
}

const RowFiles::Seen& RowFiles::find(const std::vector<std::string>& paths) {
    std::string key;
    for (const std::string& path : paths)
        key += path + '\n';
    const auto [found, added] = seen_.try_emplace(key);
    if (!added || paths.empty())
        return found->second;
    std::wstring place = std::filesystem::path(toWide(paths.front())).root_name().wstring();
    const std::lock_guard lock(work_->mutex);
    const auto [queue, isNew] = work_->wanted.try_emplace(place);
    queue->second.push_back({std::move(key), paths});
    if (isNew)
        std::thread([work = work_, place = std::move(place)] { read(work, place); }).detach();
    return found->second;
}

void RowFiles::read(const std::shared_ptr<Work>& work, const std::wstring& place) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::unique_lock lock(work->mutex);
    while (!work->wanted[place].empty()) {
        const Work::Wanted next = std::move(work->wanted[place].front());
        work->wanted[place].pop_front();
        const uint64_t opening = work->opening;
        lock.unlock();
        Work::Read made{.key = next.key};
        made.missing = missingFiles(next.paths).size();
        const std::string& first = next.paths.front();
        if (made.missing < next.paths.size()) {
            if (next.paths.size() == 1 && isPicture(first) && canRead(first))
                made.image = CGImageSource(URL::fileURLWithPath(first))
                                 .createThumbnailAtIndex(0, {.thumbnailMaxPixelSize = pictureSize,
                                                                .createThumbnailFromImageAlways = true,
                                                                .createThumbnailWithTransform = true});
            if (!made.image)
                made.icon = readIcon(first);
        }
        lock.lock();
        if (opening != work->opening)
            continue;
        work->done.push_back(std::move(made));
        // Several that are done at nearly the same time are shown together.
        if (!std::exchange(work->told, true)) {
            DispatchQueue::main.async([work] {
                if (work->owner)
                    work->owner->take();
            });
        }
    }
    work->wanted.erase(place);
    lock.unlock();
    if (SUCCEEDED(com))
        CoUninitialize();
}

void RowFiles::take() {
    std::vector<Work::Read> done;
    {
        const std::lock_guard lock(work_->mutex);
        done.swap(work_->done);
        work_->told = false;
    }
    if (done.empty())
        return;
    for (Work::Read& each : done) {
        Seen& seen = seen_[each.key];
        seen.known = true;
        seen.missing = each.missing;
        seen.picture = static_cast<bool>(each.image);
        if (each.image) {
            seen.image = NSImage(std::move(each.image));
        } else if (each.icon) {
            auto* const kept = new IconPixels(std::move(*each.icon));
            seen.image = NSImage(
                kept->data(), IconStore::size, IconStore::size, 2, [](void* kept) { delete static_cast<IconPixels*>(kept); }, kept);
        }
    }
    changed_();
}

void RowFiles::closed() {
    seen_.clear();
    const std::lock_guard lock(work_->mutex);
    ++work_->opening;
    work_->done.clear();
    // The threads take the empty ones away.
    for (auto& [place, wanted] : work_->wanted)
        wanted.clear();
}

} // namespace launcher
