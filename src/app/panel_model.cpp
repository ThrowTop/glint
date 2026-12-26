#include "app/panel_model.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <thread>
#include <utility>

using namespace aui;

namespace launcher {
namespace {

std::optional<NSWindow> window() { return NSApplication::window("launcher"); }

NSScreen screenFor(DisplaySetting setting) {
    switch (setting) {
    case DisplaySetting::pointer: return NSScreen::withMouse();
    case DisplaySetting::activeWindow: return NSScreen::main();
    case DisplaySetting::main: break;
    }
    return NSScreen::screens()[0];
}

} // namespace

PanelModel::PanelModel()
    : session_(launcherFolders(),
          {.post = [](std::function<void()> function) { DispatchQueue::main.async(std::move(function)); },
              .changed = [this] { changed(); }}),
      maximumRows_(session_.config().results),
      glass_(session_.config().glass),
      shortcut_([this](Shortcut::Request what) { DispatchQueue::main.async([this, what] { request(what); }); }) {
    session_.setQuery("");
}

void PanelModel::start() {
    useShortcut();
    // The first time there is nothing to find yet.
    if (!session_.itemCount())
        session_.refresh();
    wasRefreshing_ = session_.refreshing();
    // Without its shortcut nothing else would tell.
    if (!shortcutProblem_.empty())
        show();
}

void PanelModel::useShortcut() {
    const std::string& text = session_.config().hotkey;
    const bool set = shortcut_.set(parseHotkey(text));
    shortcutProblem_ = set ? "" : std::format("The shortcut {} is taken by another program.", text);
}

void PanelModel::request(Shortcut::Request what) {
    if (what == Shortcut::Request::toggle && shown_)
        hide();
    else
        show();
}

void PanelModel::show() {
    const auto panel = window();
    if (!panel)
        return;
    if (!shown_) {
        const NSScreen screen = screenFor(session_.config().display);
        const CGRect area = screen.visibleFrame();
        const float width = layout::width + 2 * layout::margin;
        panel->setFrameTopLeftPoint({std::round(area.origin.x + (area.size.width - width) / 2),
                                        std::round(area.origin.y + area.size.height * 0.2f) - layout::margin},
            screen);
    }
    shown_ = true;
    POINT pointer{};
    GetCursorPos(&pointer);
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    panel->makeKeyAndOrderFront();
    withAnimation(Animation::snappy(0.25f), [this] { settled = true; });
    // After the first picture is on its way.
    DispatchQueue::main.async([this] {
        if (!shortcutProblem_.empty()) {
            useShortcut();
            redraw();
        }
        session_.refresh();
        wasRefreshing_ = true;
    });
}

void PanelModel::hide() {
    if (!shown_)
        return;
    shown_ = false;
    if (const auto panel = window())
        panel->orderOut();
    // Now, so the next opening finds it ready.
    settled = false;
    setQuery("");
}

void PanelModel::changed() {
    const bool finished = wasRefreshing_ && !session_.refreshing();
    wasRefreshing_ = session_.refreshing();
    if (finished) {
        useShortcut();
        // Rows on the screen stay as they are, unless there were none to begin with.
        if (!shown_ || session_.rows().empty())
            session_.setQuery(query.get());
    }
    redraw();
}

const std::vector<Row>& PanelModel::rows() const {
    (void)revision_.get();
    return session_.rows();
}

const Row* PanelModel::listed() const {
    const std::vector<Row>& all = rows();
    return listing_.get() && listedRow_ < all.size() ? &all[listedRow_] : nullptr;
}

std::string PanelModel::notice() const {
    (void)revision_.get();
    if (!query.get().empty())
        return "";
    if (!shortcutProblem_.empty())
        return shortcutProblem_;
    if (!session_.itemCount())
        return session_.refreshing() ? "Looking for your programs…" : "No programs were found.";
    const std::vector<std::string> problems = session_.problems();
    return problems.empty() ? "" : problems.front();
}

NSImage PanelModel::icon(const Row& row) {
    if (!row.iconFile.empty()) {
        const auto [found, added] = fileIcons_.try_emplace(row.iconFile);
        // Read once, on a thread of its own: the row has its symbol until then.
        if (added) {
            std::thread([this, file = row.iconFile] {
                CGImageSource source{URL(file)};
                CGImage image = source.createThumbnailAtIndex(0, {.thumbnailMaxPixelSize = IconStore::size,
                                                                     .createThumbnailFromImageAlways = true,
                                                                     .createThumbnailWithTransform = true});
                if (image) {
                    DispatchQueue::main.async([this, file, image = std::move(image)]() mutable {
                        fileIcons_[file] = NSImage(std::move(image));
                        redraw();
                    });
                }
            }).detach();
        }
        return found->second;
    }
    const IconStore::Icon* stored = session_.icons().find(row.iconKey);
    if (!stored || !stored->pixels)
        return {};
    CachedIcon& cached = storeIcons_[row.iconKey];
    if (cached.pixels != stored->pixels) {
        cached.pixels = stored->pixels;
        cached.image = NSImage(
            stored->pixels->data(), IconStore::size, IconStore::size, 2,
            [](void* kept) { delete static_cast<std::shared_ptr<const IconPixels>*>(kept); },
            new std::shared_ptr<const IconPixels>(stored->pixels));
    }
    return cached.image;
}

size_t PanelModel::count() const {
    const Row* row = listed();
    return row ? row->actions.size() : session_.rows().size();
}

void PanelModel::setQuery(std::string text) {
    listing_ = false;
    selected = 0;
    query = text;
    session_.setQuery(std::move(text));
    redraw();
}

void PanelModel::move(int by) {
    POINT pointer{};
    GetCursorPos(&pointer);
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    const size_t rows = count();
    if (!rows)
        return;
    const auto next = static_cast<ptrdiff_t>(selected.get()) + by;
    selected = static_cast<size_t>(std::clamp<ptrdiff_t>(next, 0, static_cast<ptrdiff_t>(rows) - 1));
}

void PanelModel::point(size_t index) {
    POINT pointer{};
    GetCursorPos(&pointer);
    if (pointer.x == pointerX_ && pointer.y == pointerY_)
        return;
    pointerX_ = pointer.x;
    pointerY_ = pointer.y;
    if (index < count())
        selected = index;
}

void PanelModel::activate(size_t index) {
    if (index >= count())
        return;
    const size_t row = listing_.get() ? listedRow_ : index;
    const size_t action = listing_.get() ? index : 0;
    const std::vector<RowAction>& actions = session_.rows()[row].actions;
    if (actions.empty())
        return;
    if (Session::keepsOpen(actions[action].kind)) {
        session_.act(row, action);
        listing_ = false;
        selected = 0;
        redraw();
        return;
    }
    // Out of sight first: opening a program can take a while. The rows are needed until it is done.
    shown_ = false;
    if (const auto panel = window())
        panel->orderOut();
    if (!session_.act(row, action))
        MessageBeep(MB_ICONWARNING);
    settled = false;
    setQuery("");
}

bool PanelModel::showActions() {
    const std::vector<Row>& all = session_.rows();
    if (listing_.get() || selected.get() >= all.size() || all[selected.get()].actions.size() < 2)
        return false;
    listedRow_ = selectedRow_ = selected.get();
    listing_ = true;
    selected = 0;
    return true;
}

bool PanelModel::hideActions() {
    if (!listing_.get())
        return false;
    listing_ = false;
    selected = selectedRow_;
    return true;
}

} // namespace launcher
