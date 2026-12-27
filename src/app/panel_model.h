#pragma once

#include "aui.h"

#include "app/pictures.h"
#include "app/session.h"
#include "platform/windows_preview.h"
#include "platform/windows_shortcut.h"

#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace launcher {

namespace layout {
// Concentric corners: the panel's radius is the highlighted row's plus the padding between them.
inline constexpr float width = 680;
inline constexpr float padding = 8;
inline constexpr float fieldHeight = 56;
inline constexpr float rowHeight = 48;
inline constexpr float rowSpacing = 2;
inline constexpr float rowRadius = 14;
inline constexpr float noticeHeight = 32;
inline constexpr float previewWidth = 380;
inline constexpr float margin = 48; // around the panel, for its shadow
inline constexpr float tileSpacing = 6;
inline constexpr float tileCaption = 18;
// Tiles are square, with their names below when they are large enough for it.
inline constexpr float tileWidth(size_t columns) {
    return (width - 2 * padding - static_cast<float>(columns - 1) * tileSpacing) / static_cast<float>(columns);
}
inline constexpr float tileHeight(size_t columns) {
    return columns > 6 ? tileWidth(columns) : tileWidth(columns) * 0.7f + tileCaption;
}
inline constexpr float listHeight(size_t rows) {
    return rows ? static_cast<float>(rows) * (rowHeight + rowSpacing) - rowSpacing + padding : 0;
}
} // namespace layout

// What the preview shows of a row.
struct Shown {
    std::string key; // of the row; another one is another preview
    std::string title, subtitle;
    aui::NSImage image;
    std::string symbol, color;
    bool icon = true; // the image is only that
    std::string text;
    bool code = false;
    std::vector<std::pair<std::string, std::string>> facts;
};

// What the panel shows and what its keys do. Main thread.
class PanelModel {
public:
    PanelModel();

    // Called once the application runs.
    void start();
    void request(Shortcut::Request request);
    void show();
    void hide();

    // Read in a body, these run it again when they change.
    const std::vector<Session::Page>& pages() const;
    const std::vector<Row>& rows() const { return pages().back().rows; }
    std::string notice() const;
    aui::NSImage icon(const Row& row);
    // The same for a tile, large.
    aui::NSImage tile(const Row& row);

    // Of the selected row; null while the preview is not shown.
    const Shown* preview();
    void togglePreview();

    size_t columns() const { return session_.columns(); }
    size_t visibleRows() const { return static_cast<size_t>(maximumRows_); }
    // Of the window, with the most rows and the shadow around the panel.
    aui::CGSize windowSize() const {
        return {layout::width + layout::previewWidth + 2 * layout::margin,
            layout::fieldHeight + layout::listHeight(visibleRows()) + layout::noticeHeight + 2 * layout::margin};
    }
    // Read in a body, it runs again when a setting changes.
    const Config& config() const {
        (void)revision_.get();
        return session_.config();
    }
    GlassSetting glass() const { return session_.config().glass; }
    const std::string& font() const { return session_.config().font; }
    std::optional<aui::ColorScheme> appearance() const;

    // For the settings window.
    void openSettings();
    bool chosen(const std::string& name) const { return session_.choices().contains(name); }
    void choose(const std::string& name, std::optional<std::string> value);
    const std::vector<Session::ExtensionInfo>& extensions() const { return extensions_; }
    bool extensionOn(size_t index) const { return index < extensions_.size() && extensions_[index].on; }
    void turnExtension(size_t index, bool on);
    std::string importFlow();
    const std::string& shortcutProblem() const { return shortcutProblem_; }
    // Without the shortcut while another one is typed.
    void listen(bool on);
    void redraw() { revision_ = revision_.get() + 1; }

    const Folders& folders() const { return session_.folders(); }

    void setQuery(std::string text);
    void move(int by);
    // By rows of tiles, or as move in a list.
    void moveLines(int by);
    void point(size_t index);
    // Does an action of a row; the first is Enter's.
    void activate(size_t row, size_t action = 0);
    // False when the selected row has no action with this shortcut.
    bool press(const std::string& shortcut);
    // Does one of the panelCommands, or puts the text after "query " into the field.
    bool command(std::string_view name);
    // Lists the selected row's actions. False when there are no others than Enter's.
    bool showActions();
    // Puts a command's word into the field, or lists the actions.
    void complete();
    // To the page below. False on the search.
    bool back();

    aui::ObservationTracked<std::string> query;
    aui::ObservationTracked<size_t> selected = 0;
    // The panel has its full size: it grows to it when it opens.
    aui::ObservationTracked<bool> settled = false;
    // Changes when the launcher and not the owner has written the query: the cursor belongs behind it then.
    aui::ObservationTracked<int> written = 0;
    // Rows have been awaited for so long that it should show.
    aui::ObservationTracked<bool> busy = false;

private:
    void changed();
    void useShortcut();
    // Shows what the session has, after its page or query changed.
    void follow(size_t select);
    void openWith(std::string text);
    void watchBusy();
    const Row* previewed() const;
    // For what other threads and timers call back: it does nothing once the model is gone.
    template <class F> auto whileAlive(F function) const { return guard(alive_, std::move(function)); }
    template <class F> static auto guard(std::weak_ptr<const char> alive, F function) {
        return [alive = std::move(alive), function = std::move(function)]() mutable {
            if (!alive.expired())
                function();
        };
    }

    aui::ObservationTracked<int> revision_ = 0;
    int waits_ = 0;
    aui::ObservationTracked<std::optional<bool>> previewing_; // what the owner chose; otherwise it depends on the rows
    Shown preview_;
    int previews_ = 0;
    bool shown_ = false;
    size_t opened_ = 0; // by which shortcut
    bool wasRefreshing_ = false;
    std::string shortcutProblem_;
    // Where the pointer was at the last key: rows moving below it do not count as pointing.
    long pointerX_ = 0, pointerY_ = 0;

    struct CachedIcon {
        std::shared_ptr<const IconPixels> pixels;
        aui::NSImage image;
    };
    std::unordered_map<std::string, CachedIcon> storeIcons_;
    Pictures pictures_{[this] { redraw(); }};

    Session session_;
    int maximumRows_;
    bool listening_ = true;
    std::vector<Session::ExtensionInfo> extensions_;
    std::shared_ptr<const char> alive_ = std::make_shared<const char>();
    Shortcut shortcut_;
};

} // namespace launcher
