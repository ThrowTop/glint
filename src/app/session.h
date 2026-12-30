#pragma once

#include "core/config.h"
#include "core/history.h"
#include "core/icon_store.h"
#include "core/item.h"
#include "core/pick_list.h"
#include "core/pins.h"
#include "core/search.h"
#include "lua/extension_host.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_desktop.h"
#include "platform/windows_folders.h"
#include "platform/windows_text.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace launcher {

enum class ActionKind {
    open,
    openFile, // remembered in the history only with ExtensionRow::learn
    switchTo, // the open window of a program
    closeWindow,
    openAsAdministrator,
    openOlder, // the Control Panel's page of the same name
    showInFolder,
    copyPath,
    copyAddress,
    copyResult,
    uninstall, // looks it up among what is installed
    copyOfActivity,
    pin,
    unpin,
    command,      // puts its word into the field
    extensionSettings, // shows them in the settings window
    item,         // does what an extension's item does
    extension,    // the function of an extension
    stopActivity, // or removes one that has ended
    pick,         // of a list that another program gave
    update,       // to the version that is ready
    whatsNew,     // in that version
};

struct RowAction {
    ActionKind kind = ActionKind::open;
    std::string title;
    std::string symbol;   // an SF Symbol
    std::string shortcut; // "ctrl+shift+c"
    size_t index = 0;     // in the extension's row
    bool again = false;   // the panel stays as it is, for the next one
};

struct Row {
    std::string title;
    std::string subtitle;
    // The first of these that is there: in the icon store, an image file, the icon of a file, a color, the tag, the symbol.
    std::string iconKey;
    std::string iconFile;
    std::string iconOf;
    std::string color;
    std::string tag;
    std::string symbol;
    std::string accessory;
    double progress = -1; // 0 to 1
    bool pinned = false;
    bool running = false;
    // Enter only shows the actions, so what is hard to take back needs a second one.
    bool asks = false;
    // The first is what Enter does; the right arrow shows them all.
    std::vector<RowAction> actions;

    Item item;
    ExtensionRow extension;
    std::string result;  // of a sum
    uint64_t window = 0; // the front one of a program
    uint64_t activity = 0;
    size_t place = 0;   // in the list that another program gave
    bool plain = false; // no row of the list has a picture
};

// Everything the panel shows and does, without the panel. For the window's thread, except where a function says so.
//
// There is a stack of pages: the search, on it the actions of a row, or a page of an extension. Typing concerns the top.
class Session {
public:
    struct Callbacks {
        // Runs the function on the window's thread later. Called from other threads.
        std::function<void(std::function<void()>)> post;
        // The rows, the icons, the settings or the problems are different.
        std::function<void()> changed;
        // The settings window is asked for, with the extension to show there, or none.
        std::function<void(std::string extension)> settings;
        std::function<void()> restart = {}; // the same for starting the launcher anew
        std::function<void()> update = {}; // or for the version that waits
        std::function<void()> lookForUpdate = {}; // or for looking whether there is one
        // One opens the launcher with this in the field.
        std::function<void(std::string)> openWith;
        // Or shows what can be done with these files, through showFiles.
        std::function<void(std::vector<std::string>)> filesChosen;
        // The window the owner came from gets the keys while the panel stays open, and gives them back.
        std::function<void(bool away)> aside = {};
        // What was opened with act has worked, or not. The history has it by now, so an empty search can begin with it.
        std::function<void(bool worked)> opened = {};
        // What extensions show above the panel looks different now.
        std::function<void()> pills = {};
        // What is copied goes into the history, when the extension for it asks. Not for a trial or test: it is the owner's.
        bool listensToClipboard = false;
    };

    struct Page {
        uint64_t id = 0; // another one for every page that is opened
        std::string title;
        std::string query;
        std::optional<Row> origin;
        size_t left = 0; // the row below from which it was opened
        // What it lists: the search, the origin's actions and what extensions can do with its file, what an extension's function gives, the activities, or what another program gave.
        enum class Kind { search, actions, extension, tasks, pick } kind = Kind::search;
        size_t extension = 0;
        int function = 0;

        std::vector<Row> own;                     // of the launcher
        size_t good = 0;                          // so many of them match well; the others wait while held
        bool held = false;                        // until files, which can come above them, are there
        std::optional<size_t> above;              // the handler whose files do
        std::map<size_t, std::vector<Row>> given; // of extensions, by their handler
        bool old = false;                         // given is for the query before, until something comes
        std::vector<Row> rows;                    // both
        uint64_t number = 0;
        bool waiting = false;
    };

    // Fast enough for the start: reads the launcher's own files and nothing from Windows.
    Session(Folders folders, Callbacks callbacks);
    ~Session();

    // Goes on with the data of another folder.
    void useData(std::filesystem::path folder);

    const Config& config() const { return config_; }
    // What the settings window changes, by its name in config.lua; nothing takes back an earlier choice.
    // Without save it counts at once and is written with saveChosen, for something that changes many times a second.
    void choose(const std::string& name, std::optional<std::string> value, bool save = true);
    void saveChosen();

    // Every key there is now, the owner's own before the usual ones and those: in the panel, or everywhere in Windows.
    struct Key {
        std::string shortcut, use; // as in core/config.h
        std::string extension;     // that asks for it; empty otherwise
    };
    std::vector<Key> panelKeys() const;
    std::vector<Key> globalKeys() const;
    // What a key in the panel does unless the owner or the selected row says otherwise. Empty for nothing.
    std::string usualUse(std::string_view shortcut) const;
    // The same for one everywhere in Windows.
    std::string usualGlobalUse(std::string_view shortcut) const;
    // For the owner to read.
    std::string titleOf(const std::string& use) const;
    // What extensions offer. Counts up when they have been loaded.
    const std::vector<ExtensionCommand>& commands() const { return commands_; }
    size_t commandLoads() const { return commandLoads_; }
    // Whether there is an item or program with this title.
    bool knows(const std::string& title) const;

    // Takes over aliases, the font and programs kept on top. Says what came of it.
    std::string importFlow();

    // A word that calls an extension.
    struct Keyword {
        std::string was, now; // in its file, and as the owner has it
        std::string other;    // another extension that it calls too
    };
    struct ExtensionInfo {
        std::string name;
        std::string about; // the comment its init.lua begins with
        std::vector<Keyword> keywords;
        std::vector<ExtensionOption> options; // none while it is off
        bool on = true;
        bool own = false;     // in the data folder
        bool bundled = false; // one of this name came with the launcher
    };
    std::vector<ExtensionInfo> extensions() const;
    // Gives a word that calls an extension another one in its place, or itself again when that is empty.
    void nameKeyword(const std::string& extension, const std::string& was, const std::string& now);
    void press(const ExtensionOption& button) { extensions_->run(button); }
    // Copies one that came with the launcher into the data folder, where it counts instead and can be changed. Returns
    // what went wrong.
    std::optional<std::string> modify(const std::string& extension);
    // The way back; the owner's copy goes into the recycle bin.
    std::optional<std::string> revert(const std::string& extension);
    std::filesystem::path folderOf(const std::string& extension) const { return folders_.data / L"extensions" / toWide(extension); }
    // Puts the activities on top. False when there are none.
    bool showTasks();
    // Ends one that goes on.
    void stopTask(uint64_t activity) { extensions_->stop(activity & 0xffffffff); }
    // Takes one that has ended out of the list.
    void removeTask(uint64_t activity) { std::erase_if(activities_, [&](const Activity& each) { return each.id == activity; }); }
    // Work of extensions, also some that has ended. What is chosen for them counts once it has ended, because loading them
    // again would end it.
    const std::vector<Activity>& activities() const { return activities_; }
    // What extensions show above the panel, by number. A click is the first action when that has no symbol; the others are
    // buttons.
    const std::map<size_t, ExtensionRow>& pills() const { return pills_; }
    // For just before the panel opens: those of before are shown until they are asked, but not what is too old for that.
    void dropOldPills();
    void press(const ExtensionRow& pill, size_t action, bool stays) { extensions_->run(pill, action, stays); }
    bool startsLater() const { return startsLater_; }
    bool loadsExtensions() const { return loadingCommands_ || startsLater_; }
    // Commands and programs are all there. They come soon after the start.
    bool ready() const { return !loadingCommands_ && !(refreshing_ && indexed_.empty()); }
    // The query with the owner's word in place of an extension's own.
    std::string renamed(std::string query) const;

    const Choices& choices() const { return choices_; }
    const Folders& folders() const { return folders_; }
    const IconStore& icons() const { return icons_; }
    size_t itemCount() const { return search_.items().size(); }

    // Problems of the configuration, the extensions and the launcher's files, for the owner to read.
    std::vector<std::string> problems() const;

    // The rows are there when it returns, except those of extensions, which come in below them.
    void setQuery(std::string query);
    const std::string& query() const { return top().query; }
    const std::vector<Row>& rows() const { return top().rows; }
    // Not 0 while rows are held back for the files that can come above them; another number for every query.
    uint64_t held() const { return top().held ? top().number : 0; }
    // Shows them now. What comes later is below them.
    void showHeld();
    bool waitingForExtensions() const { return top().waiting; }

    // All pages, the search first.
    const std::vector<Page>& pages() const { return pages_; }
    // How many pages lie below the top one.
    // How many tiles stand beside each other; 0 for a list.
    size_t columns() const { return columnsOf(top()); }
    static size_t columnsOf(const Page& page) {
        // Only when nothing else is among them.
        return page.own.empty() && !page.rows.empty() ? page.rows.front().extension.columns : 0;
    }
    // The ways the top page's list can be shown, given with its first row, or null.
    const ExtensionRow* offers() const {
        const Page& page = top();
        return page.own.empty() && !page.rows.empty() && page.rows.front().extension.choices.size() > 1 ? &page.rows.front().extension
                                                                                                        : nullptr;
    }
    // Shows it so. The rows follow when the extension has answered.
    void offer(size_t choice);
    size_t depth() const { return pages_.size() - 1; }
    // What the top page is about; empty for the search.
    const std::string& title() const { return top().title; }
    // The row it was opened from, or null for the search.
    const Row* origin() const { return depth() ? &*top().origin : nullptr; }

    // Puts the actions of a row on top. False when there are none but Enter's.
    bool showActions(size_t row);
    // Marks a row that is a file, or takes the mark away. The marks stay while other things are searched.
    bool mark(size_t row);
    bool marked(const Row& row) const { return std::ranges::contains(marked_, row.item.path); }
    const std::vector<std::string>& marks() const { return marked_; }
    // Files are marked, and Enter is about all of them; not while a page shows what can be done.
    bool marking() const {
        return !marked_.empty() && std::ranges::none_of(pages_, [](const Page& page) { return page.kind == Page::Kind::actions; });
    }
    // Puts what can be done with all marked files on top.
    void showMarked(size_t row);
    // The same for files that were not found here, on an empty search.
    void showFiles(std::vector<std::string> paths);
    // Back to the page below, and which of its rows was left. Nothing on the search itself.
    std::optional<size_t> back();
    // Shows only this list, in place of the search, until something is chosen or the search comes back. Then done gets its
    // place in the list, or nothing; what is chosen is not remembered. Returns the row to select.
    size_t pick(std::shared_ptr<const Pick> list, std::function<void(std::optional<size_t>)> done);
    const Pick* picking() const { return pick_.get(); }
    // Back to an empty search.
    void reset();
    // The same because the panel is out of sight. Nothing goes on that is not an action.
    void close();

    // Hide the panel first unless staysOpen. False when it did not work; what Windows has to open is told later, by opened.
    bool act(size_t row, size_t action);
    // Does what the item or program with this title does, and tells whether it worked: at once, or once Windows knows. It does
    // not when there is none.
    void run(const std::string& title, std::string typed, std::function<void(bool worked)> done);
    // What is typed on the search, without the word that calls an extension.
    std::string typed() const;
    // The row an extension wants to be selected first; told once.
    std::optional<size_t> takeWish() { return std::exchange(wish_, std::nullopt); }
    bool staysOpen(size_t row, size_t action) const;
    // The action of a row with this shortcut, or with this title.
    std::optional<size_t> actionWith(size_t row, std::string_view shortcut) const;
    std::optional<size_t> actionNamed(size_t row, std::string_view title) const;

    // Brings the index, icons, configuration and extensions up to date in the background; for just after opening. The
    // rows on the screen stay as they are until the next query.
    void refresh();
    bool refreshing() const { return refreshing_; }

    // A newer version of Glint is ready: the empty search has a row for it from the next time on. Empty for none.
    void setUpdate(std::string version) { update_ = std::move(version); }
    const std::string& update() const { return update_; }

private:
    const Page& top() const { return pages_.back(); }
    Page& top() { return pages_.back(); }
    void fillSearch(Page& page);
    void arrange(Page& page);
    void useOwnKeys(std::vector<RowAction>& actions) const;
    void tellSettings();
    void ask(Page& page);
    void tell(ExtensionHost::Query asked);
    bool runCommand(const std::string& id, std::string typed = {});
    void push(Page page);
    void endPick(std::optional<size_t> place);
    // The index is the row's on the top page.
    void remember(const std::string& id, std::u32string_view query);
    // Calls the function on the window's thread once Windows has told, unless the session is gone by then.
    std::function<void(bool)> later(std::function<void(bool worked)> done) const;
    // For what act opens: beside telling it, does this when it worked.
    std::function<void(bool)> opens(std::function<void()> then = {});
    UsedFiles usedFiles() const;
    bool perform(const Row& row, const RowAction& action, size_t index);

    // False for a file that must not be written over.
    bool mayWrite(const char* name) const { return dataAvailable_ && !unreadable_.contains(name); }
    void readData();
    void loadConfiguration();
    void startExtensions();
    void startExtensionsSoon();
    void setItems(std::vector<Item> items);
    void takeRows(uint64_t query, size_t handler, std::vector<ExtensionRow> rows);
    void takeAnswered(uint64_t query);
    void takeActivity(Activity activity);
    void takePill(size_t number, std::optional<ExtensionRow> pill);
    void takeWindows(std::vector<OpenWindow> windows);
    Row rowFor(const Item& item) const;
    Row rowFor(ExtensionRow given) const;
    Row rowFor(const Activity& activity) const;
    static Row rowFor(const Pick& pick, size_t place);
    const OpenWindow* windowOf(const Item& item) const;
    // Runs the function on the window's thread, unless the session is gone by then.
    void post(std::function<void()> function);
    std::string dataStamp() const;
    std::vector<std::filesystem::path> extensionFolders() const;

    Folders folders_;
    Callbacks callbacks_;
    bool dataAvailable_ = true;
    std::set<std::string> unreadable_; // files that are there but could not be read, so nothing writes over them

    Config config_;
    Choices choices_;
    std::string stamp_;         // of the configuration and extensions in use
    std::vector<Item> indexed_; // without aliases
    std::vector<ExtensionCommand> commands_;
    std::vector<ExtensionOption> options_;
    size_t commandLoads_ = 0;
    std::string update_;
    bool startsLater_ = false;
    bool unsaved_ = false; // choices
    bool loadingCommands_ = false; // those of before are still shown
    std::string chosenMeanwhile_;  // the id of one of them, which runs once they are there
    std::vector<OpenWindow> windows_;
    std::vector<Activity> activities_;
    std::map<size_t, ExtensionRow> pills_;
    Search search_{{}};
    History history_;
    Pins pins_;
    IconStore icons_;
    std::vector<std::string> fileProblems_, aliasProblems_, extensionProblems_;

    std::vector<Page> pages_ = std::vector<Page>(1);
    std::u32string folded_; // the query of the search
    uint64_t number_ = 0;
    std::optional<size_t> wish_;
    std::vector<std::string> marked_; // paths
    std::shared_ptr<const Pick> pick_;
    std::function<void(std::optional<size_t>)> picked_;
    uint64_t host_ = 0; // counts the extension hosts; an earlier one's calls no longer count
    uint64_t lastPage_ = 0;
    bool refreshing_ = false;
    bool open_ = false; // extensions show nothing on an empty search before

    std::shared_ptr<Session*> self_;
    std::atomic<bool> stopping_ = false;
    std::thread refresher_;
    const std::shared_ptr<ClipboardHistory> clipboard_; // none without a folder for it
    std::unique_ptr<ClipboardRecorder> recorder_;       // only while it is wanted
    std::unique_ptr<ExtensionHost> extensions_; // last, so it stops first
};

} // namespace launcher
