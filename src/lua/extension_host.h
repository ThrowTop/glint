#pragma once

#include "core/clips.h"
#include "core/config.h"
#include "platform/windows_files.h"

#include <lua.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace launcher {

class ClipboardHistory;
class Extension;
struct ExtensionTask;

struct ExtensionAction {
    std::string title;
    std::string symbol;   // an SF Symbol
    std::string shortcut; // "ctrl+d"
    std::string query;    // to put into the field, instead of calling a function
    int function = 0;     // in the extension's Lua state
    bool page = false;    // the function answers the queries of a page of its own
    bool keepsOpen = false;
    bool again = false; // Shift with its key does it too, and the panel stays for the next one
};

struct ExtensionPreview {
    std::string file; // shown as what it is
    std::string text;
    bool code = false; // the text, in a font with equal widths
    bool lua = false;  // and in the colors of Lua
    bool open = false; // by itself, unless the owner has chosen otherwise
    std::vector<std::pair<std::string, std::string>> facts; // names and values, in place of those of the file
    bool operator==(const ExtensionPreview&) const = default;
};

// What a row shows: some lines of a text or a picture, in place of its icon, title and subtitle, or files beside these.
struct ExtensionContent {
    std::string text;
    int lines = 3; // at most
    std::string image;
    int width = 0, height = 0; // of the picture, in pixels: its room is kept until it is read
    std::vector<std::string> files; // their icon is the first one's, and the row says when they are gone
    bool empty() const { return text.empty() && image.empty() && files.empty(); }
    bool operator==(const ExtensionContent&) const = default;
};

struct ExtensionRow {
    std::string title;
    std::string subtitle;
    std::string icon;   // an image file
    std::string iconOf; // a file or program to show with its own icon
    std::string symbol;
    std::string color; // "#rrggbb", shown in place of the icon
    std::string tag; // a few letters in a pill, in place of the icon
    std::string accessory;
    std::string info; // a line below its actions
    double progress = -1; // 0 to 1
    ExtensionContent content;
    bool pinned = false; // a small pin beside the accessory
    ExtensionPreview preview;
    // Whether the preview opens by itself for it, when the row or the owner's settings of the extension say so.
    std::optional<bool> opensPreview;
    std::string file; // what the row is; the launcher then knows its icon, its preview and what can be done with it
    // The first is what Enter does. Can be empty.
    std::vector<ExtensionAction> actions;
    bool selected = false; // from the start
    bool learn = false; // its file, when something is done with it
    double expires = 0; // of a pill: from this time on it is not shown before it was asked for anew
    size_t columns = 0; // the list is shown as tiles, this many beside each other
    // Of the whole list, in its first row: ways to show it, such as by what it is sorted, and the one that counts now.
    std::vector<ExtensionAction> choices;
    size_t chosen = 0;
    size_t extension = 0;
    uint64_t query = 0;
};

// What the search finds of an extension: the word that calls it, or something it does at once.
struct ExtensionCommand {
    std::string keyword; // empty for an item
    std::string was; // the keyword its file gives, where the owner has another one in its place
    std::string extension;
    int function = 0; // of an item
    std::string title;
    std::string subtitle;
    std::string symbol;
    std::string iconOf;
    std::string words; // more that find it
    bool confirm = false;
    bool keepsOpen = false;
    size_t index = 0; // of the extension
    // Shortcuts it would like: in the panel, and everywhere. The owner's choice counts before them.
    std::string key, hotkey;
    bool operator==(const ExtensionCommand&) const = default;
};

// A setting of an extension, for the settings window.
struct ExtensionOption {
    enum class Kind { toggle, number, choice, text, list, folder, file, color, button };
    std::string extension;
    std::string name;
    std::string title, about;
    Kind kind = Kind::text;
    OptionValue value, usual; // as it is now, and without the owner
    std::optional<double> least, most; // of a number
    double step = 1;
    std::vector<std::pair<OptionValue, std::string>> choices; // with their titles
    std::string label; // of the button
    int function = 0;  // of the button
    size_t index = 0;  // of the extension
};

// The first word, in small letters, and what follows it. Both empty while no space ends the first word: "kill" can still
// become another word, "kill " is the command.
std::pair<std::string, std::string> splitCommand(std::string_view text);

// A key and what the owner reads for it.
using KeyList = std::vector<std::pair<std::string, std::string>>;

// Work an extension goes on with, also while the launcher is closed.
struct Activity {
    enum class State { running, done, failed, gone };
    uint64_t id = 0;
    State state = State::running;
    std::string title;
    std::string text;
    std::string file; // what came of it, to open
    std::string copy; // such as a link, to put on the clipboard; also while it runs
    // Shown when its pill is opened: lines, each with a name and a value when a tab divides it.
    std::string details;
    bool opens = false; // the pill, by itself
    double progress = -1;
    bool seen = false; // for the launcher: it had ended when the panel closed
};

// The folders that are extensions, by name. A later folder's replaces an earlier one of the same name.
std::map<std::string, std::filesystem::path> findExtensions(const std::vector<std::filesystem::path>& folders);

// Runs the extensions on a thread of its own, which sleeps while there is nothing to do. What waits for something, such
// as a web request, is a coroutine, so the others go on.
class ExtensionHost {
public:
    // All are called on the host's thread.
    struct Callbacks {
        // The commands, once all extensions are loaded.
        std::function<void(std::vector<ExtensionCommand>)> commands;
        // Before them, the settings that the extensions have. Can be left out.
        std::function<void(std::vector<ExtensionOption>)> options;
        // The rows of one handler for a query, in place of those it gave before.
        std::function<void(uint64_t query, size_t handler, std::vector<ExtensionRow> rows)> rows;
        // No more rows come for the query.
        std::function<void(uint64_t query)> answered;
        // An action that keeps the panel open has ended, so rows can be different now.
        std::function<void()> acted;
        // An action needs the window the owner came from in front, while the panel stays; then no longer. On any thread.
        std::function<void(bool away)> aside = {};
        std::function<void(Activity)> activity;
        // What an extension shows above the panel, by the number of its pill; nothing takes it away. Its first action is
        // for a click when it has no symbol, all others are buttons.
        std::function<void(size_t pill, std::optional<ExtensionRow>)> pill = {};
        // One asks for the settings window.
        std::function<void()> settings;
        std::function<void()> restart = {}; // the same for starting the launcher anew
        std::function<void()> lookForUpdate = {}; // or for a newer version
        // One opens the launcher with this in the field.
        std::function<void(std::string)> openWith;
        // One shows what can be done with these files.
        std::function<void(std::vector<std::string>)> filesChosen;
        // One does what the item or program with this title does.
        std::function<void(std::string)> start;
        // One changes a setting of the launcher, or takes back what was chosen for it.
        std::function<void(std::string name, std::optional<std::string> value)> choose;
        // One opens files in the owner's editor, or in the one it names.
        std::function<void(std::vector<std::string> paths, int line, std::string editor)> edit;
        // What was copied is to be recorded with these limits, or not at all. After loading.
        std::function<void(std::optional<ClipLimits>)> recordClipboard = {};
        // An error or printed text of an extension.
        std::function<void(std::string text)> report;
    };

    // By the extension's name, as JSON. "false" keeps it from being loaded.
    using Settings = std::map<std::string, std::string>;

    // Every folder in these with an init.lua is an extension; a later one replaces an earlier one of the same name. The
    // storage folder is for what they save, the cache for the names of files. The config.lua beside it is an extension too when it has commands.
    ExtensionHost(std::vector<std::filesystem::path> folders, std::filesystem::path storage, Settings settings,
        Callbacks callbacks, Settings launcherSettings = {}, std::filesystem::path cache = {},
        std::shared_ptr<ClipboardHistory> clipboard = {});
    // Ends what is running and waits for it.
    ~ExtensionHost();

    struct Query {
        uint64_t number = 0; // has to rise; the work for older ones is given up
        std::string text; // empty for what they show when nothing is typed
        // The page to ask, or else all extensions.
        size_t extension = 0;
        int function = 0;
        // Not a query: what else can be done with this file.
        std::string file;
        bool program = false; // the file is one that the index has
        std::vector<std::string> files; // or with all of these
        UsedFiles used; // chosen before, for glint.findFiles
        // Earlier queries whose rows are still in use.
        std::vector<uint64_t> kept;
        bool nothing = false; // asks nothing, only gives up what is still going on
    };
    void query(Query query);
    // Whether an extension finds files for everything that is typed, so there can be some to wait for. Known before the commands.
    bool findsFiles() const { return findsFiles_; }

    // Does what an item does.
    // An item, which is told what was typed when a key called it.
    void run(const ExtensionCommand& item, std::string typed = {});
    // Does what the button among an extension's settings is for.
    void run(const ExtensionOption& button);
    // The panel is open: the pills are asked for now, and again as often as they say until it closes.
    void opened();
    // The panel has closed: what was only kept to answer faster can go.
    void closed();
    // Something extensions can wait for has happened: "open", "close" or "choose" with a title.
    void happened(std::string event, std::string about = "");

    // Does an action of a row that is still in use. Again: the panel stays, and the rows are not asked for anew.
    void run(const ExtensionRow& row, size_t action, bool again = false);
    // Shows its list in another of the ways it offers.
    void choose(const ExtensionRow& row, size_t choice);

    // For an extension that asks for the settings window.
    void openSettings() const {
        if (callbacks_.settings)
            callbacks_.settings();
    }
    void restart() const {
        if (callbacks_.restart)
            callbacks_.restart();
    }
    void lookForUpdate() const {
        if (callbacks_.lookForUpdate)
            callbacks_.lookForUpdate();
    }
    void openWith(std::string text) const {
        if (callbacks_.openWith)
            callbacks_.openWith(std::move(text));
    }

    void chooseFiles(std::vector<std::string> files) const {
        if (callbacks_.filesChosen)
            callbacks_.filesChosen(std::move(files));
    }
    void startItem(std::string title) const {
        if (callbacks_.start)
            callbacks_.start(std::move(title));
    }
    // The launcher's settings, for glint.settings, and its keys, for glint.keys.
    void use(Settings launcherSettings, KeyList keys) {
        const std::lock_guard lock(mutex_);
        launcherSettings_ = std::move(launcherSettings);
        keys_ = std::move(keys);
    }
    KeyList keys() {
        const std::lock_guard lock(mutex_);
        return keys_;
    }
    Settings launcherSettings() {
        const std::lock_guard lock(mutex_);
        return launcherSettings_;
    }
    void choose(std::string name, std::optional<std::string> value);

    // Ends the work of an activity.
    void stop(uint64_t activity);

private:
    friend class Extension;
    friend struct ExtensionApi;

    struct Run {
        size_t extension = 0;
        uint64_t query = 0;
        ExtensionAction action;
        std::string typed;
        bool stays = false; // the panel
    };
    // What waiting work gives back: for a line of output with a function to call, or its end.
    struct Event {
        uint64_t task = 0;
        std::optional<std::string> line;
        std::function<int(lua_State*)> results;
    };

    void work();
    void load();
    // Runs a file and keeps the extension if that works.
    void load(const std::string& name, const std::filesystem::path& file, std::vector<ExtensionCommand>& commands,
        std::vector<ExtensionOption>& options);
    void answer(Query query);
    void act(const Run& run);
    void take(const Event& event);
    // With a text for the function, and also whether it is the path of a folder or program.
    void start(Extension& extension, int function, const std::string* text, uint64_t query, size_t handler,
        bool keepsOpen, std::optional<bool> folder = std::nullopt, const std::vector<std::string>* files = nullptr,
        bool program = false, bool stays = false, std::optional<size_t> pillAfter = std::nullopt);
    // Goes on with a task until it waits or ends.
    void go(uint64_t id, int arguments);
    void finish(uint64_t id);
    void post(Event event);

    // What an extension shows above the panel while that is open.
    struct Pill {
        size_t extension = 0;
        int function = 0;
        std::chrono::duration<double> every{}; // 0: only on opening and after its buttons
        std::chrono::steady_clock::time_point next = never;
        uint32_t round = 0;
        bool failed = false; // then it is not asked again
    };
    static constexpr auto never = std::chrono::steady_clock::time_point::max();
    void turn(bool open);
    // Anew also when it is just being asked.
    void askPill(size_t pill, bool opening, bool anew);
    void answerPill(ExtensionTask& task);

    std::vector<std::filesystem::path> folders_;
    std::filesystem::path storage_;
    Settings settings_;
    FileSearch files_;
    Callbacks callbacks_;
    const std::shared_ptr<ClipboardHistory> clipboard_; // can be none

    // Only on the thread.
    std::vector<std::unique_ptr<Extension>> extensions_;
    std::map<uint64_t, std::unique_ptr<ExtensionTask>> tasks_;
    std::map<uint64_t, std::jthread> waits_; // by task; they can outlive it for a moment
    uint64_t current_ = 0;                   // the query being answered
    uint64_t nextTask_ = 0;
    UsedFiles used_; // of that query
    std::vector<Pill> pills_;
    bool open_ = false; // the panel
    std::optional<ClipLimits> recorded_; // as an extension asked while it was loaded

    std::mutex mutex_;
    Settings launcherSettings_;
    KeyList keys_;
    std::condition_variable wake_;
    std::optional<Query> next_;
    std::deque<Run> runs_;
    std::vector<std::pair<std::string, std::string>> happened_;
    std::deque<Event> events_;
    std::vector<uint64_t> stops_;
    std::optional<bool> turned_; // the panel has opened or closed
    bool stopping_ = false;
    std::atomic<uint64_t> newest_ = 0;
    std::atomic<bool> stop_ = false;
    std::atomic<bool> findsFiles_ = false;
    std::atomic<bool> hooked_ = false; // an extension waits for something that happens
    std::thread thread_; // last, so everything it uses exists
};

} // namespace launcher
