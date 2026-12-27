#include "app/pictures.h"

#include "core/icon_store.h"
#include "platform/windows_icons.h"
#include "platform/windows_web.h"

#include <windows.h>

#include <objbase.h>

#include <format>
#include <optional>
#include <span>
#include <utility>

using namespace aui;

namespace launcher {
namespace {

constexpr size_t threadCount = 6;

NSImage iconImage(const std::string& file) {
    auto pixels = readIcon(file);
    if (!pixels)
        return {};
    auto kept = std::make_unique<const IconPixels>(std::move(*pixels));
    const void* const data = kept->data();
    return NSImage(
        static_cast<const uint8_t*>(data), IconStore::size, IconStore::size, 2,
        [](void* kept) { delete static_cast<const IconPixels*>(kept); }, const_cast<IconPixels*>(kept.release()));
}

NSImage image(const CGImageSource& source, int size) {
    CGImage image = source.createThumbnailAtIndex(
        0, {.thumbnailMaxPixelSize = size, .createThumbnailFromImageAlways = true, .createThumbnailWithTransform = true});
    return image ? NSImage(std::move(image)) : NSImage();
}

} // namespace

// Shared with the threads, which can be in the middle of one when the pictures go.
struct Pictures::Work {
    std::mutex mutex;
    std::deque<Wanted> wanted;
    std::vector<std::pair<std::string, NSImage>> done;
    size_t running = 0;
    bool told = false;
    Pictures* owner = nullptr; // for the main thread only
};

Pictures::Pictures(std::function<void()> changed) : changed_(std::move(changed)), work_(std::make_shared<Work>()) {
    work_->owner = this;
}

Pictures::~Pictures() {
    closed();
    work_->owner = nullptr;
}

NSImage Pictures::find(Source source, const std::string& of, int size) {
    std::string key = std::format("{}:{}:{}", static_cast<int>(source), size, of);
    const auto [found, added] = images_.try_emplace(key);
    if (!added)
        return found->second;
    const std::lock_guard lock(work_->mutex);
    work_->wanted.push_back({std::move(key), source, of, size});
    if (work_->running < threadCount) {
        ++work_->running;
        threads_.emplace_back([work = work_](std::stop_token stop) { read(work, stop); });
    }
    return {};
}

void Pictures::read(const std::shared_ptr<Work>& work, std::stop_token stop) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::unique_lock lock(work->mutex);
    while (!work->wanted.empty()) {
        const Wanted next = std::move(work->wanted.front());
        work->wanted.pop_front();
        lock.unlock();
        NSImage made;
        if (next.source == Source::icon) {
            made = iconImage(next.of);
        } else if (next.of.starts_with("https://") || next.of.starts_with("http://")) {
            const WebAnswer answer = fetch({.address = next.of}, stop);
            if (answer.status == 200)
                made = image(CGImageSource(std::span(
                                 reinterpret_cast<const uint8_t*>(answer.body.data()), answer.body.size())),
                    next.size);
        } else {
            made = image(CGImageSource(URL::fileURLWithPath(next.of)), next.size);
        }
        lock.lock();
        if (!made)
            continue;
        work->done.emplace_back(next.key, std::move(made));
        // Several that are done at nearly the same time are shown together.
        if (!std::exchange(work->told, true)) {
            DispatchQueue::main.async([work] {
                if (work->owner)
                    work->owner->take();
            });
        }
    }
    --work->running;
    lock.unlock();
    if (SUCCEEDED(com))
        CoUninitialize();
}

void Pictures::take() {
    std::vector<std::pair<std::string, NSImage>> done;
    {
        const std::lock_guard lock(work_->mutex);
        done.swap(work_->done);
        work_->told = false;
    }
    for (auto& [key, image] : done)
        images_[key] = std::move(image);
    changed_();
}

void Pictures::closed() {
    {
        const std::lock_guard lock(work_->mutex);
        for (const Wanted& each : work_->wanted)
            images_.erase(each.key);
        work_->wanted.clear();
    }
    std::erase_if(images_, [](const auto& each) {
        // Also those that could not be read, which can be different the next time. The size is between the colons of the
        // key.
        return !each.second || std::atoi(each.first.c_str() + 2) > IconStore::size;
    });
    for (std::jthread& thread : threads_) {
        thread.request_stop();
        thread.detach();
    }
    threads_.clear();
}

} // namespace launcher
