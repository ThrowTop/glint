#pragma once

#include "core/config.h"
#include "core/history.h"
#include "core/icon_store.h"
#include "core/item.h"
#include "core/pins.h"
#include "core/search.h"
#include "lua/extension_host.h"
#include "platform/windows_folders.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace launcher {

enum class ActionKind {
    open,
    openAsAdministrator,
    showInFolder,
    copyPath,
    copyAddress,
    copyResult,
    pin,
    unpin,
    extension
};

struct RowAction {
    ActionKind kind = ActionKind::open;
    std::string title;
    std::string symbol; // an SF Symbol
};

struct Row {
    std::string title;
    std::string subtitle;
    // In the icon store, or an image file, or neither: then the symbol.
    std::string iconKey;
    std::string iconFile;
    std::string symbol;
    bool pinned = false;
    // The first is what Enter does; the right arrow shows them all.
    std::vector<RowAction> actions;

    Item item;
    ExtensionRow extension;
    std::string result; // of a sum
};

// Everything the panel shows and does, without the panel. For the window's thread, except where a function says so.
class Session {
public:
    struct Callbacks {
        // Runs the function on the window's thread later. Called from other threads.
        std::function<void(std::function<void()>)> post;
        // The rows, the icons, the settings or the problems are different.
        std::function<void()> changed;
    };

    // Fast enough for the start: reads the launcher's own files and nothing from Windows.
    Session(Folders folders, Callbacks callbacks);
    ~Session();

    const Config& config() const { return config_; }
    const Folders& folders() const { return folders_; }
    const IconStore& icons() const { return icons_; }
    size_t itemCount() const { return search_.items().size(); }

    // Problems of the configuration, the extensions and the launcher's files, for the owner to read.
    std::vector<std::string> problems() const;

    // The rows are there when it returns, except those of extensions, which come in below them.
    void setQuery(std::string query);
    const std::vector<Row>& rows() const { return rows_; }
    bool waitingForExtensions() const { return waiting_; }

    // Can take a while, so hide the panel first unless keepsOpen. False when it did not work.
    bool act(size_t row, size_t action);
    static bool keepsOpen(ActionKind kind) { return kind == ActionKind::pin || kind == ActionKind::unpin; }

    // Brings the index, icons, configuration and extensions up to date in the background; for just after opening. The
    // rows on the screen stay as they are until the next query.
    void refresh();
    bool refreshing() const { return refreshing_; }

private:
    void loadConfiguration();
    void startExtensions();
    void setItems(std::vector<Item> items);
    void takeExtensionRows(uint64_t query, std::vector<ExtensionRow> rows, bool last);
    Row rowFor(const Item& item) const;
    // Runs the function on the window's thread, unless the session is gone by then.
    void post(std::function<void()> function);
    std::string dataStamp() const;

    Folders folders_;
    Callbacks callbacks_;
    bool dataAvailable_ = true;

    Config config_;
    std::string stamp_;         // of the configuration and extensions in use
    std::vector<Item> indexed_; // without aliases
    Search search_{{}};
    History history_;
    Pins pins_;
    IconStore icons_;
    std::vector<std::string> fileProblems_, aliasProblems_, extensionProblems_;

    std::string query_;
    std::u32string folded_;
    uint64_t number_ = 0;
    std::vector<Row> rows_;
    bool waiting_ = false;
    bool refreshing_ = false;

    std::shared_ptr<Session*> self_;
    std::atomic<bool> stopping_ = false;
    std::thread refresher_;
    std::unique_ptr<ExtensionHost> extensions_; // last, so it stops first
};

} // namespace launcher
