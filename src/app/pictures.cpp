#include "app/pictures.h"

#include "core/icon_store.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_icons.h"
#include "platform/windows_text.h"
#include "platform/windows_web.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <utility>

using namespace aui;

namespace launcher {
namespace {

constexpr size_t threadCount = 6;
// Windows answers E_PENDING while it still loads an icon, above all the first time. Then it is asked again after these.
constexpr std::chrono::milliseconds pauses[] = {std::chrono::milliseconds(40), std::chrono::milliseconds(150), std::chrono::milliseconds(600)};
constexpr size_t seenCount = 64; // more than the rows that a list keeps ready
constexpr size_t keptCount = 64; // small ones while the panel is closed; the graphics card takes far more for each than its 16 KB

NSImage iconImage(IconPixels pixels) {
    auto* const kept = new IconPixels(std::move(pixels));
    return NSImage(
        kept->data(), IconStore::size, IconStore::size, 2,
        [](void* kept) { delete static_cast<IconPixels*>(kept); }, kept);
}

CGImage image(const CGImageSource& source, int size) {
    return source.createThumbnailAtIndex(
        0, {.thumbnailMaxPixelSize = size, .createThumbnailFromImageAlways = true, .createThumbnailWithTransform = true});
}

CGImage image(const std::string& content, int size) {
    return image(CGImageSource(std::span(reinterpret_cast<const uint8_t*>(content.data()), content.size())), size);
}

} // namespace

// What the threads share. Closing begins another one, and those in the middle of a picture end with theirs.
struct Pictures::Work {
    // An NSImage is for the main thread only.
    struct Read {
        std::string key;
        std::optional<IconPixels> icon;
        CGImage image;
    };
    std::mutex mutex;
    std::deque<Wanted> wanted; // the next one first

    // Behind those of the same time, before earlier ones.
    void want(Wanted&& what) {
        const auto place = what.round == always ? wanted.begin() : std::ranges::find_if(wanted, [&](const Wanted& each) { return each.round < what.round; });
        wanted.insert(place, std::move(what));
    }
    std::vector<Read> done;
    size_t running = 0;
    bool told = false;
    std::stop_source stop;
    Pictures* owner = nullptr; // for the main thread only
};

Pictures::Pictures(std::function<void()> changed) : changed_(std::move(changed)), work_(std::make_shared<Work>()) {
    work_->owner = this;
}

Pictures::~Pictures() {
    work_->stop.request_stop();
    work_->owner = nullptr;
}

NSImage Pictures::find(Source source, const std::string& of, int size) {
    std::string key = std::format("{}:{}:{}", static_cast<int>(source), size, of);
    if (source == Source::seen)
        use(key);
    const auto [found, added] = images_.try_emplace(key);
    Kept& kept = found->second;
    kept.used = ++uses_;
    const uint64_t round = source == Source::seen || source == Source::lasting ? always : round_;
    const bool again = std::exchange(kept.round, round) != round;
    if (kept.image || (!added && !again))
        return kept.image;
    const std::lock_guard lock(work_->mutex);
    if (!added) {
        const auto waits = std::ranges::find(work_->wanted, key, &Wanted::key);
        // Otherwise it is being read, or cannot be.
        if (waits != work_->wanted.end()) {
            Wanted wanted = std::move(*waits);
            work_->wanted.erase(waits);
            wanted.round = round;
            work_->want(std::move(wanted));
        }
        return {};
    }
    work_->want({std::move(key), source, of, size, round});
    if (work_->running < threadCount) {
        ++work_->running;
        std::thread([work = work_] { read(work); }).detach();
    }
    return {};
}

void Pictures::end() {
    const std::lock_guard lock(work_->mutex);
    std::erase_if(work_->wanted, [&](const Wanted& wanted) {
        if (wanted.round >= round_)
            return false;
        // Not known any more, or it would never be read.
        images_.erase(wanted.key);
        return true;
    });
}

void Pictures::use(const std::string& key) {
    std::erase(seen_, key);
    seen_.push_back(key);
    if (seen_.size() <= seenCount)
        return;
    const std::string old = std::move(seen_.front());
    seen_.erase(seen_.begin());
    images_.erase(old);
    const std::lock_guard lock(work_->mutex);
    std::erase_if(work_->wanted, [&](const Wanted& wanted) { return wanted.key == old; });
}

void Pictures::read(const std::shared_ptr<Work>& work) {
    const std::stop_token stop = work->stop.get_token();
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::unique_lock lock(work->mutex);
    while (!work->wanted.empty() && !stop.stop_requested()) {
        const auto now = std::chrono::steady_clock::now();
        const auto ready = std::ranges::find_if(work->wanted, [&](const Wanted& each) { return each.from <= now; });
        if (ready == work->wanted.end()) {
            // One is enough to wait for those to be asked for again.
            if (work->running > 1)
                break;
            lock.unlock();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            lock.lock();
            continue;
        }
        Wanted next = std::move(*ready);
        work->wanted.erase(ready);
        lock.unlock();
        Work::Read made{.key = next.key};
        if (next.source == Source::icon) {
            made.icon = readIcon(next.of);
        } else if (next.of.starts_with("https://") || next.of.starts_with("http://")) {
            const WebAnswer answer = fetch({.address = next.of}, stop);
            if (answer.status == 200)
                made.image = image(answer.body, next.size);
        } else if (isProtected(toWide(next.of))) {
            if (const auto content = readProtected(toWide(next.of)))
                made.image = image(*content, next.size);
        } else {
            made.image = image(CGImageSource(URL::fileURLWithPath(next.of)), next.size);
        }
        lock.lock();
        if (!made.icon && !made.image) {
            if (next.source == Source::icon && next.tries < static_cast<int>(std::size(pauses))) {
                next.from = std::chrono::steady_clock::now() + pauses[next.tries++];
                work->wanted.push_back(std::move(next));
            }
            continue;
        }
        work->done.push_back(std::move(made));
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
    std::vector<Work::Read> done;
    {
        const std::lock_guard lock(work_->mutex);
        done.swap(work_->done);
        work_->told = false;
    }
    for (Work::Read& each : done) {
        // Not one that was forgotten meanwhile.
        if (const auto found = images_.find(each.key); found != images_.end())
            found->second.image = each.icon ? iconImage(std::move(*each.icon)) : NSImage(std::move(each.image));
    }
    changed_();
}

void Pictures::closed() {
    work_->stop.request_stop();
    work_->owner = nullptr;
    work_ = std::make_shared<Work>();
    work_->owner = this;
    for (const std::string& key : std::exchange(seen_, {}))
        images_.erase(key);
    std::erase_if(images_, [](const auto& each) {
        // Also those that could not be read, which can be different the next time. The size is between the colons of the
        // key.
        return !each.second.image || std::atoi(each.first.c_str() + 2) > IconStore::size;
    });
    if (images_.size() <= keptCount)
        return;
    std::vector<uint64_t> uses;
    for (const auto& [key, kept] : images_)
        uses.push_back(kept.used);
    const auto oldest = uses.end() - keptCount;
    std::ranges::nth_element(uses, oldest);
    std::erase_if(images_, [limit = *oldest](const auto& each) { return each.second.used < limit; });
}

} // namespace launcher
