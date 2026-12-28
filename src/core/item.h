#pragma once

#include <string>
#include <vector>

namespace launcher {

enum class ItemKind {
    application,
    // Manuals, websites, uninstallers: what installers put in the Start menu beside the program.
    extra,
    setting,
    // A page or dialog of the old Control Panel.
    control,
    // An address or file from an alias in the configuration. Never in the saved index.
    link,
    // A word that calls an extension, which is its id. Not in the saved index either.
    command,
};

struct Item {
    // What Windows opens: "shell:AppsFolder\...", "ms-settings:..." or a dialog of the Control Panel. Also names the item in the history.
    std::string id;
    std::string title;
    // More words that find the item, separated by spaces.
    std::string keywords;
    // The program or file behind it. Empty for Windows apps and settings pages.
    std::string path;
    ItemKind kind = ItemKind::application;
    // Whether Windows can run it as administrator.
    bool elevates = false;
    // Changes when a Windows app is updated, and its icon perhaps with it. Empty for programs.
    std::string version;
    // From the configuration, so not in the saved index either.
    std::vector<std::string> aliases;
    // The Control Panel's page of the same name, for a settings page. Not in the saved index: there it is an item of its own.
    std::string older = {};

    bool operator==(const Item&) const = default;
};

// Joins the Control Panel's pages with the settings pages of the same name, which get their words.
void joinOlderPages(std::vector<Item>& items);

} // namespace launcher
