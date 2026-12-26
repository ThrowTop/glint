#pragma once

#include "aui.h"

#include "app/session.h"
#include "platform/windows_shortcut.h"

#include <string>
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
inline constexpr float margin = 48; // around the panel, for its shadow
inline constexpr float listHeight(size_t rows) {
    return rows ? static_cast<float>(rows) * (rowHeight + rowSpacing) - rowSpacing + padding : 0;
}
} // namespace layout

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
    const std::vector<Row>& rows() const;
    // The row whose actions are listed instead of the rows, or null.
    const Row* listed() const;
    std::string notice() const;
    aui::NSImage icon(const Row& row);

    size_t visibleRows() const { return static_cast<size_t>(maximumRows_); }
    GlassSetting glass() const { return glass_; }
    const Folders& folders() const { return session_.folders(); }

    void setQuery(std::string text);
    void move(int by);
    void point(size_t index);
    void activate(size_t index);
    // Lists the selected row's actions. False when there are no others than Enter's.
    bool showActions();
    bool hideActions();

    aui::ObservationTracked<std::string> query;
    aui::ObservationTracked<size_t> selected = 0;
    // The panel has its full size: it grows to it when it opens.
    aui::ObservationTracked<bool> settled = false;

private:
    void changed();
    void redraw() { revision_ = revision_.get() + 1; }
    void useShortcut();
    size_t count() const;

    aui::ObservationTracked<int> revision_ = 0;
    aui::ObservationTracked<bool> listing_ = false;
    size_t listedRow_ = 0;
    size_t selectedRow_ = 0; // to come back to from the actions
    bool shown_ = false;
    bool wasRefreshing_ = false;
    std::string shortcutProblem_;
    // Where the pointer was at the last key: rows moving below it do not count as pointing.
    long pointerX_ = 0, pointerY_ = 0;

    struct CachedIcon {
        std::shared_ptr<const IconPixels> pixels;
        aui::NSImage image;
    };
    std::unordered_map<std::string, CachedIcon> storeIcons_;
    std::unordered_map<std::string, aui::NSImage> fileIcons_;

    Session session_;
    int maximumRows_;
    GlassSetting glass_;
    Shortcut shortcut_;
};

} // namespace launcher
