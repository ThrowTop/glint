#include "app/session.h"

#include "core/calculator.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "platform/windows_actions.h"
#include "platform/windows_icons.h"
#include "platform/windows_index.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <system_error>
#include <utility>

namespace launcher {
namespace {

int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

Session::Session(Folders folders, Callbacks callbacks)
    : folders_(std::move(folders)), callbacks_(std::move(callbacks)), self_(std::make_shared<Session*>(this)) {
    std::error_code error;
    // A chosen folder can be on a drive that is not there now. Then nothing is saved, instead of beginning anew.
    std::filesystem::create_directories(folders_.data, error);
    dataAvailable_ = std::filesystem::is_directory(folders_.data, error);
    if (!dataAvailable_)
        fileProblems_.push_back("The data folder is not available; nothing will be remembered.");

    const auto read = [&](const wchar_t* name, auto load, auto& into) {
        const std::filesystem::path file = folders_.data / name;
        if (auto loaded = load(file)) {
            into = std::move(*loaded);
        } else if (std::filesystem::exists(file, error)) {
            // Kept, because the next save would write over it.
            std::filesystem::path aside = file;
            aside += L".damaged";
            std::filesystem::rename(file, aside, error);
            fileProblems_.push_back(std::format(
                "{} could not be read and is kept as {}.", file.filename().string(), aside.filename().string()));
        }
    };
    read(L"history.tsv", loadHistory, history_);
    read(L"pins.tsv", loadPins, pins_);
    if (dataAvailable_ && !std::filesystem::exists(folders_.data / L"config.lua", error))
        replaceFile(folders_.data / L"config.lua", newConfigFile());

    icons_ = loadIcons(folders_.cache / L"icons.bin");
    loadConfiguration();
    setItems(loadIndex(folders_.cache / L"index.tsv").value_or(std::vector<Item>()));
    startExtensions();
}

Session::~Session() {
    // The threads end first, because they read self_. What they have posted finds it gone.
    stopping_ = true;
    if (refresher_.joinable())
        refresher_.join();
    extensions_.reset();
    self_.reset();
}

void Session::post(std::function<void()> function) {
    callbacks_.post([weak = std::weak_ptr(self_), function = std::move(function)] {
        if (weak.lock())
            function();
    });
}

std::vector<std::string> Session::problems() const {
    std::vector<std::string> all = fileProblems_;
    for (const std::string& problem : config_.problems)
        all.push_back("config.lua: " + problem);
    for (const std::string& problem : aliasProblems_)
        all.push_back("config.lua: " + problem);
    all.append_range(extensionProblems_);
    return all;
}

void Session::loadConfiguration() {
    std::error_code error;
    const std::filesystem::path file = folders_.data / L"config.lua";
    config_ = std::filesystem::exists(file, error) ? loadConfig(file) : Config();
    stamp_ = dataStamp();
}

void Session::startExtensions() {
    extensionProblems_.clear();
    extensions_.reset();
    extensions_ = std::make_unique<ExtensionHost>(std::vector{folders_.extensions, folders_.data / L"extensions"},
        ExtensionHost::Callbacks{
            .rows =
                [this](uint64_t query, std::vector<ExtensionRow> rows, bool last) {
                    post([this, query, rows = std::move(rows), last]() mutable {
                        takeExtensionRows(query, std::move(rows), last);
                    });
                },
            .report =
                [this](std::string text) {
                    post([this, text = std::move(text)] {
                        // An extension can fail with every letter typed.
                        if (extensionProblems_.size() == 50)
                            extensionProblems_.erase(extensionProblems_.begin());
                        extensionProblems_.push_back(text);
                        callbacks_.changed();
                    });
                },
        });
}

void Session::setItems(std::vector<Item> items) {
    indexed_ = std::move(items);
    std::vector<Item> named = indexed_;
    // Before the first index nothing has a name yet.
    aliasProblems_ = applyAliases(named, config_.aliases);
    if (indexed_.empty())
        aliasProblems_.clear();
    search_ = Search(std::move(named));
}

Row Session::rowFor(const Item& item) const {
    Row row;
    row.title = item.title;
    row.item = item;
    row.iconKey = iconKey(item);
    row.pinned = pins_.has(folded_, item.id);
    row.actions.push_back({ActionKind::open, "Open", "arrow.up.forward.app"});
    switch (item.kind) {
    case ItemKind::application:
        row.subtitle = !item.path.empty() ? item.path : item.id.contains("steam://") ? "Steam game" : "App";
        row.symbol = "app";
        break;
    case ItemKind::extra:
        row.subtitle = !item.path.empty() ? item.path : "Website";
        row.symbol = "doc";
        break;
    case ItemKind::setting:
        row.subtitle = "Windows Settings";
        row.symbol = "gear";
        break;
    case ItemKind::link:
        row.subtitle = item.id;
        row.symbol = item.path.empty() ? "globe" : "doc";
        break;
    }
    if (item.elevates)
        row.actions.push_back({ActionKind::openAsAdministrator, "Run as Administrator", "lock.shield"});
    if (!item.path.empty()) {
        row.actions.push_back({ActionKind::showInFolder, "Show in Folder", "folder"});
        row.actions.push_back({ActionKind::copyPath, "Copy Path", "doc.on.doc"});
    } else if (item.kind == ItemKind::link) {
        row.actions.push_back({ActionKind::copyAddress, "Copy Address", "doc.on.doc"});
    }
    if (row.pinned)
        row.actions.push_back({ActionKind::unpin, "Remove from Top", "pin.slash"});
    else
        row.actions.push_back(
            {ActionKind::pin, folded_.empty() ? "Keep on Top" : std::format("Keep on Top for \"{}\"", query_), "pin"});
    return row;
}

void Session::setQuery(std::string query) {
    query_ = std::move(query);
    folded_ = fold(query_).letters;
    rows_.clear();
    if (const auto result = calculate(query_)) {
        Row row;
        row.title = *result;
        row.subtitle = query_;
        row.symbol = "equal";
        row.result = *result;
        row.actions.push_back({ActionKind::copyResult, "Copy Result", "doc.on.doc"});
        rows_.push_back(std::move(row));
    }
    const size_t room = static_cast<size_t>(config_.results) - rows_.size();
    for (const Result& found : search_.find(query_, history_, pins_, now(), room))
        rows_.push_back(rowFor(*found.item));
    waiting_ = true;
    extensions_->query(++number_, query_);
}

void Session::takeExtensionRows(uint64_t query, std::vector<ExtensionRow> rows, bool last) {
    if (query != number_)
        return;
    for (ExtensionRow& given : rows) {
        Row row;
        row.title = given.title;
        row.subtitle = given.subtitle;
        row.iconFile = given.icon;
        row.symbol = "puzzlepiece.extension";
        for (const ExtensionAction& action : given.actions)
            row.actions.push_back({ActionKind::extension, action.title, ""});
        row.extension = std::move(given);
        rows_.push_back(std::move(row));
    }
    waiting_ = !last;
    callbacks_.changed();
}

bool Session::act(size_t rowIndex, size_t actionIndex) {
    if (rowIndex >= rows_.size() || actionIndex >= rows_[rowIndex].actions.size())
        return false;
    // A copy, because the rows change below.
    const Row row = rows_[rowIndex];
    const ActionKind kind = row.actions[actionIndex].kind;
    switch (kind) {
    case ActionKind::open:
    case ActionKind::openAsAdministrator:
        if (!openItem(row.item.id, kind == ActionKind::open ? OpenMode::normal : OpenMode::administrator))
            return false;
        history_.choose(folded_, row.item.id, now());
        history_.prune(now());
        if (dataAvailable_)
            saveHistory(folders_.data / L"history.tsv", history_);
        return true;
    case ActionKind::showInFolder: return showInFolder(row.item.path);
    case ActionKind::copyPath: return copyText(row.item.path);
    case ActionKind::copyAddress: return copyText(row.item.id);
    case ActionKind::copyResult: return copyText(row.result);
    case ActionKind::pin:
    case ActionKind::unpin:
        if (kind == ActionKind::pin)
            pins_.add(folded_, row.item.id);
        else
            pins_.remove(folded_, row.item.id);
        if (dataAvailable_)
            savePins(folders_.data / L"pins.tsv", pins_);
        setQuery(query_);
        callbacks_.changed();
        return true;
    case ActionKind::extension: extensions_->run(row.extension, actionIndex); return true;
    }
    return false;
}

// Changes when the configuration or an extension is edited, added or removed. Read on opening, instead of watching.
std::string Session::dataStamp() const {
    std::string stamp;
    std::error_code error;
    const auto add = [&](const std::filesystem::path& file) {
        const auto time = std::filesystem::last_write_time(file, error);
        if (!error)
            stamp += std::format("{} {}\n", toUtf8(file.wstring()), time.time_since_epoch().count());
    };
    add(folders_.data / L"config.lua");
    std::filesystem::recursive_directory_iterator files(folders_.data / L"extensions", error);
    for (; !error && files != std::filesystem::recursive_directory_iterator(); files.increment(error)) {
        if (files->path().extension() == L".lua")
            add(files->path());
    }
    return stamp;
}

void Session::refresh() {
    if (refreshing_)
        return;
    refreshing_ = true;
    if (refresher_.joinable())
        refresher_.join();
    refresher_ =
        std::thread([this, icons = icons_, before = indexed_, aliases = config_.aliases, stamp = stamp_]() mutable {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if (dataStamp() != stamp) {
                post([this] {
                    loadConfiguration();
                    setItems(std::move(indexed_));
                    startExtensions();
                    callbacks_.changed();
                });
            }
            std::vector<Item> items = readWindowsIndex();
            if (!items.empty()) {
                if (items != before) {
                    saveIndex(folders_.cache / L"index.tsv", items);
                    post([this, items]() mutable {
                        setItems(std::move(items));
                        callbacks_.changed();
                    });
                }
                // The files of aliases have icons too.
                applyAliases(items, aliases);
                if (updateIcons(icons, items, [this] { return stopping_.load(); })) {
                    saveIcons(folders_.cache / L"icons.bin", icons);
                    post([this, icons = std::move(icons)]() mutable {
                        icons_ = std::move(icons);
                        callbacks_.changed();
                    });
                }
            }
            if (SUCCEEDED(com))
                CoUninitialize();
            post([this] {
                refreshing_ = false;
                callbacks_.changed();
            });
        });
}

} // namespace launcher
