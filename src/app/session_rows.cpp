#include "app/session_parts.h"

#include "platform/windows_icons.h"

#include <windows.h>

#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <ranges>
#include <system_error>
#include <utility>

namespace launcher {

const OpenWindow* Session::windowOf(const Item& item) const {
    if (item.kind != ItemKind::application)
        return nullptr;
    const std::string_view app = std::string_view(item.id).substr(item.id.rfind('\\') + 1);
    const auto found = std::ranges::find_if(windows_, [&](const OpenWindow& window) {
        return (!window.app.empty() && sameText(window.app, app)) ||
               (!item.path.empty() && sameText(window.program, item.path));
    });
    return found == windows_.end() ? nullptr : &*found;
}

Row Session::rowFor(const Item& item) const {
    Row row;
    row.title = item.title;
    row.item = item;
    row.iconKey = iconKey(item);
    row.pinned = pins_.has(folded_, item.id);
    if (item.kind == ItemKind::command) {
        const auto command =
            std::ranges::find_if(commands_, [&](const ExtensionCommand& command) { return idOf(command) == item.id; });
        if (command != commands_.end()) {
            row.subtitle = command->subtitle;
            row.symbol = command->symbol;
            row.accessory = command->keyword;
            row.iconOf = command->iconOf;
        }
        if (row.symbol.empty())
            row.symbol = "puzzlepiece.extension";
        if (command != commands_.end() && command->keyword.empty()) {
            row.asks = command->confirm;
            row.actions.push_back({ActionKind::item, row.asks ? item.title : "Do It", "arrow.right"});
        } else
            row.actions.push_back({ActionKind::command, "Use", "arrow.right"});
        // What config.lua adds has none.
        if (command != commands_.end() && command->extension != "config")
            row.actions.push_back({ActionKind::extensionSettings, "Extension Settings", "gearshape"});
    } else if (const OpenWindow* const window = windowOf(item)) {
        row.running = true;
        row.window = window->id;
        row.actions.push_back({ActionKind::switchTo, "Switch to Window", "macwindow"});
        row.actions.push_back({ActionKind::open, "Open Another", "plus.square", "ctrl+enter"});
    } else {
        row.actions.push_back({ActionKind::open, "Open", "arrow.up.forward.app"});
    }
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
    case ItemKind::control:
        row.subtitle = "Control Panel";
        row.symbol = "gearshape";
        break;
    case ItemKind::link:
        row.subtitle = item.id;
        row.symbol = item.path.empty() ? "globe" : "doc";
        break;
    case ItemKind::command: break;
    }
    if (!item.older.empty())
        row.actions.push_back({ActionKind::openOlder, "Open in Control Panel", "slider.horizontal.3", "ctrl+enter"});
    if (item.elevates)
        row.actions.push_back(
            {ActionKind::openAsAdministrator, "Run as Administrator", "lock.shield", "ctrl+shift+enter"});
    if (!item.path.empty()) {
        row.actions.push_back({ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"});
        row.actions.push_back({ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"});
    } else if (item.kind == ItemKind::link) {
        row.actions.push_back({ActionKind::copyAddress, "Copy Address", "doc.on.doc", "ctrl+shift+c"});
    }
    if (row.window)
        row.actions.push_back({ActionKind::closeWindow, "Close Window", "xmark", "ctrl+w"});
    if (item.kind == ItemKind::application && std::ranges::contains(commands_, "apps", &ExtensionCommand::extension))
        row.actions.push_back({ActionKind::uninstall, "Uninstall…", "trash"});
    if (row.pinned)
        row.actions.push_back({ActionKind::unpin, "Remove from Top", "pin.slash", "ctrl+p"});
    else
        row.actions.push_back({ActionKind::pin,
            folded_.empty() ? "Keep on Top" : std::format("Keep on Top for \"{}\"", pages_[0].query), "pin", "ctrl+p"});
    return row;
}

Row Session::rowFor(ExtensionRow given) const {
    Row row;
    row.title = given.title;
    row.subtitle = given.subtitle;
    row.iconFile = given.icon;
    row.iconOf = given.iconOf;
    row.color = given.color;
    row.tag = given.tag;
    row.symbol = given.symbol.empty() ? "puzzlepiece.extension" : given.symbol;
    row.accessory = given.accessory;
    row.pinned = given.pinned;
    row.progress = given.progress;
    for (size_t i = 0; i < given.actions.size(); ++i) {
        const ExtensionAction& action = given.actions[i];
        row.actions.push_back({ActionKind::extension, action.title,
            action.symbol.empty() && action.page ? "chevron.right" : action.symbol, action.shortcut, i});
        if (action.again)
            row.actions.push_back({ActionKind::extension, action.title + " and Stay Open", action.symbol,
                std::format("shift+{}", action.shortcut.empty() ? "enter" : action.shortcut), i, true});
    }
    if (!given.file.empty()) {
        if (row.iconOf.empty())
            row.iconOf = given.file;
        if (given.preview == ExtensionPreview())
            given.preview.file = given.file;
        row.item = {.id = given.file, .title = given.title, .path = given.file, .kind = ItemKind::link};
        if (row.actions.empty())
            row.actions.push_back({ActionKind::openFile, "Open", "arrow.up.forward.app"});
        for (RowAction action : {RowAction{ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"},
                 RowAction{ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"}}) {
            if (!std::ranges::contains(row.actions, action.shortcut, &RowAction::shortcut))
                row.actions.push_back(std::move(action));
        }
    }
    row.extension = std::move(given);
    return row;
}

Row Session::rowFor(const Activity& activity) const {
    Row row;
    row.title = activity.title;
    row.subtitle = activity.text;
    row.activity = activity.id;
    switch (activity.state) {
    case Activity::State::running:
        row.symbol = "arrow.triangle.2.circlepath";
        row.progress = activity.progress;
        break;
    case Activity::State::done: row.symbol = "checkmark.circle"; break;
    case Activity::State::failed: row.symbol = "exclamationmark.triangle"; break;
    case Activity::State::gone: break;
    }
    if (!activity.copy.empty())
        row.actions.push_back({ActionKind::copyOfActivity, "Copy", "doc.on.doc"});
    if (activity.state == Activity::State::running) {
        row.asks = activity.copy.empty();
        row.actions.push_back({ActionKind::stopActivity, "Stop", "stop.circle"});
    } else {
        if (!activity.file.empty()) {
            row.iconOf = activity.file;
            // As a file from an alias, so it opens and shows like one.
            row.item = {.id = activity.file, .title = activity.title, .path = activity.file, .kind = ItemKind::link};
            row.actions.push_back({ActionKind::openFile, "Open", "arrow.up.forward.app"});
            row.actions.push_back({ActionKind::showInFolder, "Show in Folder", "folder", "ctrl+o"});
            row.actions.push_back({ActionKind::copyPath, "Copy Path", "doc.on.doc", "ctrl+shift+c"});
        }
        row.actions.push_back({ActionKind::stopActivity, "Remove", "xmark"});
    }
    return row;
}

Row Session::rowFor(const Pick& pick, size_t place) {
    const PickItem& item = pick.list.items[place];
    // Nothing from the web or another PC, only from a drive.
    const auto local = [](const std::string& file) { return file.size() > 2 && file[1] == ':' && file[2] == '\\' ? file : std::string(); };
    Row row;
    row.title = item.title;
    row.subtitle = item.subtitle;
    row.iconFile = local(item.icon);
    row.iconOf = local(item.iconOf);
    row.color = item.color;
    row.symbol = item.symbol.empty() ? " " : item.symbol; // an empty place, not the usual symbol
    row.accessory = item.accessory;
    row.actions.push_back({ActionKind::pick, "Choose", "checkmark"});
    row.place = place;
    row.plain = pick.plain;
    return row;
}

} // namespace launcher
