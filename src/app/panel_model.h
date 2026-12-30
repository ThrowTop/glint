#pragma once

#include "aui.h"

#include "app/pictures.h"
#include "app/row_files.h"
#include "app/session.h"
#include "platform/windows_preview.h"
#include "platform/windows_shortcut.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace launcher {

// Sizes, from the owner's settings.
struct Look {
    float width = 680;
    float rowHeight = 48;
    float iconSize = 32;
    float titleSize = 14;
    float rowRadius = 14;
    bool inOneLine = false; // the subtitle beside the title
    std::string font, highlight;
    std::string text, secondaryText, highlightText; // empty with glass, which has its own
    static constexpr float padding = 8;
    static constexpr float fieldHeight = 56;
    static constexpr float rowSpacing = 2;
    static constexpr float noticeHeight = 32;
    static constexpr float previewWidth = 380;
    static constexpr float margin = 48; // around the panel, for its shadow
    static constexpr float taskHeight = 34; // of the pills above the panel
    static constexpr float taskRoom = taskHeight + 10;
    static constexpr float openTaskWidth = 360;
    static constexpr float tileSpacing = 6;
    static constexpr float tileCaption = 18;
    static constexpr float pictureHeight = 72; // at most, of one shown in a row

    explicit Look(const Config& config)
        : width(static_cast<float>(config.width)), rowRadius(static_cast<float>(config.radius)),
          font(config.font), highlight(config.highlight) {
        if (config.glass == GlassSetting::none) {
            text = config.text;
            secondaryText = config.secondaryText;
            highlightText = config.highlightText;
        }
        if (config.density == DensitySetting::compact) {
            rowHeight = 34;
            iconSize = 22;
            titleSize = 13;
            rowRadius = std::min(rowRadius, 11.0f);
            inOneLine = true;
        } else if (config.density == DensitySetting::large) {
            rowHeight = 60;
            iconSize = 40;
            titleSize = 16;
        }
    }

    // So that rows are drawn again when it is another one.
    bool operator==(const Look&) const = default;

    // Concentric corners: the panel's radius is the highlighted row's plus the padding between them.
    float panelRadius() const { return rowRadius + padding; }
    float inside() const { return width - 2 * padding; }
    // Around the text or picture that a row shows.
    float contentPadding() const { return rowHeight < 40 ? 6.0f : rowHeight > 50 ? 11.0f : 8.0f; }
    // What is left beside it is for the time and such.
    float pictureWidth() const { return std::clamp(inside() - 140, 100.0f, 340.0f); }
    // Large tiles have their names below.
    float tileWidth(size_t columns) const {
        return (inside() - static_cast<float>(columns - 1) * tileSpacing) / static_cast<float>(columns);
    }
    float tileHeight(size_t columns) const {
        return columns > 6 ? std::min(tileWidth(columns), 56.0f) : tileWidth(columns) * 0.7f + tileCaption;
    }
    float listHeight(size_t rows) const {
        return rows ? static_cast<float>(rows) * (rowHeight + rowSpacing) - rowSpacing + padding : 0;
    }
};

// What the preview shows of a row.
struct Shown {
    std::string key; // of the row; another one is another preview
    std::string title, subtitle;
    aui::NSImage image;
    std::string symbol, color;
    bool icon = true; // the image is only that
    std::string text;
    bool code = false, lua = false;
    std::vector<std::pair<std::string, std::string>> facts;
    bool given = false; // by an extension, and as long as they are
};

// What the panel shows and what its keys do. Main thread.
class PanelModel {
public:
    PanelModel();

    // Called once the application runs.
    // Quietly when it is started for something: then a problem is only said on the next opening.
    void start(bool quietly = false);
    void request(Shortcut::Request request);
    void show();
    void hide();
    // Open, but for a moment the window the owner came from has the keys: an action pastes into it.
    bool aside() const { return aside_; }

    // Read in a body, these run it again when they change.
    const std::vector<Session::Page>& pages() const;
    const std::vector<Row>& rows() const { return pages().back().rows; }
    std::string notice() const;
    // What there is to know of the row whose actions are shown.
    std::string info() const;
    aui::NSImage icon(const Row& row);
    // The same for a tile, large.
    aui::NSImage tile(const Row& row);
    // Around building all rows that are shown (Pictures).
    void beginPictures() { pictures_.begin(); }
    void endPictures() { pictures_.end(); }
    // One shown in a row, this many pixels at its longer side. Only for rows in sight; the body runs again when it is there.
    aui::NSImage pictureInRow(const std::string& file, int size);

    // The same for files that a row names.
    const RowFiles::Seen& filesInRow(const std::vector<std::string>& paths);

    // Rows that show their content are as high as it needs, which only their layout knows. It tells that here, before
    // anything of it is on the screen.
    struct Band {
        size_t row = 0;
        float top = 0, height = 0;
        bool operator==(const Band&) const = default;
    };
    static bool showsContent(const Session::Page& page);
    void measuredRow(uint64_t page, const Band& row, bool selected);
    void measuredList(uint64_t page, float height);
    // The selected row's place. Its height is 0 until it is known.
    Band band(uint64_t page) const;
    // Of all rows; nothing until it is known.
    std::optional<float> contentHeight(uint64_t page) const;

    // Of the selected row; null while the preview is not shown.
    const Shown* preview();
    void togglePreview();

    size_t columns() const { return session_.columns(); }
    // The ways the list can be shown, and the next or the one before it.
    const ExtensionRow* offers() const { return session_.offers(); }
    void offer(size_t choice);
    bool offerNext(int by);
    size_t visibleRows() const { return static_cast<size_t>(session_.config().results); }
    // Of the window, with the most rows and the shadow around the panel.
    aui::CGSize windowSize() const {
        const Look look = this->look();
        return {look.width + Look::previewWidth + 2 * Look::margin,
            Look::taskRoom + Look::fieldHeight + look.listHeight(visibleRows()) + Look::noticeHeight + 2 * Look::margin};
    }
    Look look() const { return Look(session_.config()); }
    // Read in a body, it runs again when a setting changes.
    const Config& config() const {
        (void)revision_.get();
        return session_.config();
    }
    GlassSetting glass() const { return session_.config().glass; }
    // None when the owner wants none: everything is in its place at once.
    aui::Animation motion(float seconds) const {
        return session_.config().animations ? aui::Animation::snappy(seconds) : aui::Animation{};
    }
    const std::string& font() const { return session_.config().font; }
    std::optional<aui::ColorScheme> appearance() const;

    // For the settings window.
    // At an extension, if one is named.
    void openSettings(std::string extension = {});
    // The extension that the settings window is to show next; empty once it does.
    aui::ObservationTracked<std::string> askedExtension;
    // Ends what extensions are doing.
    void restart();

    // Of Glint itself, for the settings window. Only an installed copy gets any.
    bool getsUpdates() const { return installed_; }
    const std::string& updateReady() const { return session_.update(); }
    aui::ObservationTracked<std::string> updateSaid; // what came of looking for one
    aui::ObservationTracked<bool> updating = false;  // looking or downloading
    enum class Asked { no, inSettings, inSearch }; // inSearch: a notification says what came of it
    void lookForUpdate(Asked asked);
    // Of the version that waits, or else of this one.
    void showWhatsNew();
    void installUpdate();
    // The desktop's, for the sample of the panel. Empty until it is read.
    aui::NSImage wallpaper();
    bool chosen(const std::string& name) const { return session_.choices().contains(name); }
    void choose(const std::string& name, std::optional<std::string> value);
    const std::vector<Session::ExtensionInfo>& extensions() const { return extensions_; }
    bool extensionOn(size_t index) const { return index < extensions_.size() && extensions_[index].on; }
    void turnExtension(size_t index, bool on);
    // The settings of an extension and the words that call it, by their places in extensions(). What is changed shows at
    // once, and counts a moment after the last change, because the extensions are loaded again for it.
    OptionValue optionValue(size_t extension, size_t option) const;
    // As it is typed: several are divided by semicolons.
    std::string optionText(size_t extension, size_t option) const;
    void setOption(size_t extension, size_t option, OptionValue value);
    std::string keyword(size_t extension, size_t word) const;
    void setKeyword(size_t extension, size_t word, std::string now);
    // Return what went wrong.
    std::optional<std::string> modifyExtension(const std::string& name);
    std::optional<std::string> revertExtension(const std::string& name);
    void press(const ExtensionOption& button) { session_.press(button); }
    // The same for something that changes many times a second, as a color does while it is dragged.
    void chooseSoon(const std::string& name, std::optional<std::string> value);
    const Session& session() const { return session_; }
    // Gives a use (core/config.h) another key, or none. The place is "key:" for the panel or "hotkey:" for everywhere.
    void rebind(const std::string& place, const std::string& before, const std::string& now, const std::string& use);
    // Forgets all of these.
    void useUsualKeys();
    // For the owner to read: the first key of a command. Empty without one.
    std::string keyOf(std::string_view use) const;
    std::string importFlow();
    // Goes on with this data folder. Returns what went wrong.
    std::optional<std::string> useData(const std::filesystem::path& folder);
    // Asks for a place and puts all the data there as one zip file; says later what came of it.
    void exportData(std::function<void(std::string)> done);
    const std::string& shortcutProblem() const { return shortcutProblem_; }
    // Without the shortcut while another one is typed.
    void listen(bool on);
    void redraw() { revision_ = revision_.get() + 1; }
    // Changes a moment after something came into the log, while that is watched.
    aui::ObservationTracked<int> logged = 0;
    void watchLog(bool on);

    const Folders& folders() const { return session_.folders(); }

    void setQuery(std::string text);
    void move(int by);
    // By rows of tiles, or as move in a list.
    void moveLines(int by);
    void point(size_t index);
    // The selected row is the one below the pointer, not one that a key or a query went to.
    bool pointed() const { return pointed_; }
    // Does an action of a row; the first is Enter's.
    void activate(size_t row, size_t action = 0);
    // As Enter, or with Ctrl as Ctrl+Enter.
    void click(size_t row, aui::EventModifiers modifiers);
    // Does what a key is for. False when that is nothing.
    bool press(const std::string& shortcut);
    // Whether it does an action of the selected row that keeps the panel open for the next one.
    bool doesAgain(const std::string& shortcut) const;
    // Does a use (core/config.h). False when there was nothing to do.
    bool command(const std::string& use);
    // Lists the selected row's actions. False when there are no others than Enter's.
    bool showActions();
    // What is going on, as a page.
    bool showTasks();
    void stopTask(uint64_t activity) { session_.stopTask(activity); }
    // Those with a pill above the panel: what goes on, and what has ended since the panel was last open.
    std::vector<const Activity*> pills() const;
    // The pill that is opened; 0 for none.
    uint64_t openPill() const;
    void togglePill(uint64_t activity);
    // Ends it, or takes it away when it has ended.
    void dropPill(uint64_t activity);
    void openFileOf(uint64_t activity, bool inFolder);
    void copyOf(uint64_t activity);
    // What extensions show above the panel, by number, and its picture.
    std::vector<std::pair<size_t, const ExtensionRow*>> extensionPills() const;
    aui::NSImage pillPicture(size_t number, const ExtensionRow& pill);
    // Does one of its actions.
    void pressPill(size_t number, size_t action);
    // Puts a command's word into the field, or lists the actions.
    void complete();
    // Puts an earlier query into the field. False when there is none.
    bool recall();
    // Marks the selected file and goes to the next row.
    bool mark();
    // The list of another program is shown, in place of everything else.
    bool picking() const { return session_.picking() != nullptr; }
    bool marking() const { return session_.marking(); }
    bool marked(const Row& row) const { return session_.marked(row); }
    // To the page below. False on the search.
    bool back();

    aui::ObservationTracked<std::string> query;
    aui::ObservationTracked<size_t> selected = 0;
    // The panel has its full size: it grows to it when it opens.
    aui::ObservationTracked<bool> settled = false;
    // Changes when the launcher and not the owner has written the query: the cursor belongs behind it then.
    aui::ObservationTracked<int> written = 0;
    // Changes whenever the panel is asked for: typing goes to the field then, wherever it went before.
    aui::ObservationTracked<int> asked = 0;
    // Then the text from here on is selected, so typing replaces it.
    std::optional<size_t> selectsFrom;
    // Rows have been awaited for so long that it should show.
    aui::ObservationTracked<bool> busy = false;

private:
    void changed();
    void takeUpdate(const std::string& version);
    void useShortcut();
    // Shows what the session has, after its page or query changed.
    void follow(size_t select);
    void openWith(std::string text);
    // Does what the item or program with this title does. With the panel open it is about what is typed there.
    void run(const std::string& title, std::function<void(bool worked)> done);
    void runAsked();
    void pick(Shortcut::Request& what);
    void leave();
    void putAway();
    void stepAside(bool away);
    void open(size_t row, size_t action);
    void watchBusy();
    void watchHeld();
    void setDraft(const std::string& name, OptionValue value);
    void takeDrafts();
    const Row* previewed() const;
    bool opensPreview() const;
    // For what other threads and timers call back: it does nothing once the model is gone.
    template <class F> auto whileAlive(F function) const { return guard(alive_, std::move(function)); }
    template <class F> static auto guard(std::weak_ptr<const char> alive, F function) {
        return [alive = std::move(alive), function = std::move(function)]() mutable {
            if (!alive.expired())
                function();
        };
    }

    // By how many rows the selection goes for a page, up or down.
    int pageStep(bool down) const;

    struct Measured {
        Band band;
        std::optional<float> height;
        std::vector<float> rows; // 0 for those not known
        bool operator==(const Measured&) const = default;
    };
    std::map<uint64_t, Measured> measured_; // by page
    aui::ObservationTracked<int> measures_ = 0;
    aui::ObservationTracked<int> revision_ = 0;
    int waits_ = 0;
    uint64_t held_ = 0; // the last query that watchHeld saw
    aui::ObservationTracked<std::optional<bool>> previewing_; // what its key chose; otherwise it depends on the settings and rows
    Shown preview_;
    // What was clicked last; without a click those open that ask for it.
    aui::ObservationTracked<std::pair<uint64_t, bool>> pill_;
    std::map<size_t, aui::NSImage> pillPictures_; // the last ones, until the next are read
    int previews_ = 0;
    bool started_ = false;
    bool shown_ = false;
    bool aside_ = false;
    void* cameFrom_ = nullptr; // the window that was in front when it opened
    std::unique_ptr<ProcessEnd> asker_; // of the list that is shown
    int picks_ = 0;
    std::vector<Shortcut::Request> asked_; // to run, once what there is to run is known
    size_t opened_ = 0; // by which shortcut
    bool wasRefreshing_ = false;
    bool installed_ = false;
    std::chrono::system_clock::time_point nextUpdate_; // not before
    std::string shortcutProblem_;
    std::vector<Session::Key> hotkeys_;   // besides the one of the panel
    std::vector<std::string> registered_; // all of them, the panel's first
    size_t commandLoads_ = 0;
    int chosenSoon_ = 0;
    std::vector<std::string> queries_; // the latest last
    size_t recalled_ = 0;              // how far back in them the field is; 0 for not at all
    std::string leftQuery_;
    std::chrono::steady_clock::time_point leftAt_;
    // Where the pointer was at the last key: rows moving below it do not count as pointing.
    long pointerX_ = 0, pointerY_ = 0;
    bool pointed_ = false;

    struct CachedIcon {
        std::shared_ptr<const IconPixels> pixels;
        aui::NSImage image;
    };
    std::unordered_map<std::string, CachedIcon> storeIcons_;
    std::string wallpaperFile_;
    aui::NSImage wallpaper_; // the pictures forget large ones when the panel closes
    Pictures pictures_{[this] { redraw(); }};
    RowFiles rowFiles_{[this] { redraw(); }};

    Session session_;
    aui::CGSize size_;
    bool listening_ = true;
    std::vector<Session::ExtensionInfo> extensions_;
    // What is changed of extensions, by its name among the choices, until they are loaded with it. The new ones are not
    // chosen yet.
    std::map<std::string, OptionValue> drafts_;
    std::set<std::string> newDrafts_;
    int draftNumber_ = 0;
    std::shared_ptr<const char> alive_ = std::make_shared<const char>();
    Shortcut shortcut_;
};

} // namespace launcher
