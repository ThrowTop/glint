#include "app/session_parts.h"

#include "core/hotkey.h"
#include "core/log.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "lua/flow_import.h"
#include "platform/windows_actions.h"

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

void Session::loadConfiguration() {
    const std::vector<std::string> before = std::move(config_.problems);
    config_ = loadConfig(folders_.data / L"config.lua", choices_);
    // It is read again with every setting that is chosen.
    for (const std::string& problem : config_.problems)
        if (!std::ranges::contains(before, problem))
            log::write(log::Level::warning, "config.lua", problem);
    stamp_ = dataStamp();
    tellSettings();
}

// For glint.settings and glint.keys.
void Session::tellSettings() {
    if (!extensions_)
        return;
    KeyList keys;
    for (const Key& key : panelKeys())
        keys.emplace_back(key.shortcut, titleOf(key.use));
    extensions_->use(settingsOf(config_), std::move(keys));
}

namespace {

std::string useOf(const ExtensionCommand& command) {
    return command.keyword.empty() ? "run " + command.title : "query " + command.keyword + " ";
}

constexpr std::string_view ofAction = "action ";

} // namespace

std::vector<Session::Key> Session::panelKeys() const {
    std::vector<Key> all;
    for (const auto& [shortcut, use] : usualKeys) {
        if (!config_.keys.contains(std::string(shortcut)))
            all.push_back({std::string(shortcut), std::string(use)});
    }
    for (const auto& [shortcut, use] : usualActionKeys) {
        if (!config_.keys.contains(std::string(shortcut)) &&
            std::ranges::none_of(config_.keys, [&](const auto& own) { return sameText(own.second, use); }))
            all.push_back({std::string(shortcut), std::string(use)});
    }
    for (const ExtensionCommand& command : commands_) {
        if (!command.key.empty() && !config_.keys.contains(command.key) && usualUse(command.key) == useOf(command))
            all.push_back({command.key, useOf(command), command.extension});
    }
    for (const auto& [shortcut, use] : config_.keys) {
        if (!use.empty())
            all.push_back({shortcut, use});
    }
    return all;
}

std::vector<Session::Key> Session::globalKeys() const {
    std::vector<Key> all;
    for (const auto& [shortcut, use] : config_.hotkeys) {
        if (!use.empty() && shortcut != plainShortcut(config_.hotkey))
            all.push_back({shortcut, use});
    }
    for (const ExtensionCommand& command : commands_) {
        // The first one that wants it gets it.
        if (!command.hotkey.empty() && !config_.hotkeys.contains(command.hotkey) &&
            command.hotkey != plainShortcut(config_.hotkey) &&
            !std::ranges::contains(all, command.hotkey, &Key::shortcut))
            all.push_back({command.hotkey, useOf(command), command.extension});
    }
    return all;
}

std::string Session::usualUse(std::string_view shortcut) const {
    if (const auto usual = std::ranges::find(usualKeys, shortcut, &UsualKey::shortcut); usual != std::end(usualKeys))
        return std::string(usual->use);
    const auto command = std::ranges::find(commands_, shortcut, &ExtensionCommand::key);
    return command == commands_.end() || shortcut.empty() ? "" : useOf(*command);
}

std::string Session::usualGlobalUse(std::string_view shortcut) const {
    const auto command = std::ranges::find(commands_, shortcut, &ExtensionCommand::hotkey);
    return command == commands_.end() || shortcut.empty() ? "" : useOf(*command);
}

std::string Session::titleOf(const std::string& use) const {
    if (const auto command = std::ranges::find(panelCommands, use, &PanelCommand::name); command != std::end(panelCommands))
        return std::string(command->title);
    if (const auto command = std::ranges::find(commands_, use.starts_with("query ") ? "query " + renamed(use.substr(6)) : use, useOf); command != commands_.end())
        return command->title;
    const std::string what = use.substr(std::min(use.find(' ') + 1, use.size()));
    return use.starts_with("query ") ? std::format("Type \"{}\"", what) : what;
}

bool Session::knows(const std::string& title) const {
    return std::ranges::any_of(commands_, [&](const auto& command) {
        return command.keyword.empty() && sameText(command.title, title);
    }) || search_.named(title);
}

// Shows the owner's shortcut with an action, and takes away the one it had.
void Session::useOwnKeys(std::vector<RowAction>& actions) const {
    if (config_.keys.empty())
        return;
    for (RowAction& action : actions) {
        const auto own = std::ranges::find_if(config_.keys, [&](const auto& key) {
            return key.second.starts_with(ofAction) &&
                   sameText(std::string_view(key.second).substr(ofAction.size()), plainTitle(action));
        });
        if (own != config_.keys.end())
            action.shortcut = own->first;
        else if (config_.keys.contains(action.shortcut))
            action.shortcut.clear();
    }
}

void Session::choose(const std::string& name, std::optional<std::string> value, bool save) {
    Choices choices = choices_;
    if (value)
        choices[name] = std::move(*value);
    else
        choices.erase(name);
    unsaved_ = choices != std::exchange(choices_, choices) || unsaved_;
    if (save)
        saveChosen();
    const Config before = config_;
    loadConfiguration();
    if (config_.aliases != before.aliases)
        setItems(std::move(indexed_));
    if (config_.extensions != before.extensions)
        startExtensionsSoon();
    callbacks_.changed();
}

void Session::saveChosen() {
    if (!std::exchange(unsaved_, false) || !mayWrite("settings.lua"))
        return;
    saveChoices(folders_.data / L"settings.lua", choices_);
    stamp_ = dataStamp();
}

std::string Session::importFlow() {
    const FlowSettings flow = readFlow(flowSettingsFolder());
    for (const Alias& alias : flow.aliases)
        choose("alias:" + alias.text, alias.target);
    if (!flow.font.empty())
        choose("font", flow.font);
    const Search search(indexed_);
    size_t pins = 0;
    // The one added last comes first.
    for (const auto& [query, title] : std::views::reverse(flow.pins)) {
        const Item* const item = search.named(title);
        if (!item)
            continue;
        pins_.add(fold(query).letters, item->id);
        ++pins;
    }
    if (mayWrite("pins.tsv"))
        savePins(folders_.data / L"pins.tsv", pins_);
    if (flow.aliases.empty() && flow.font.empty() && !pins)
        return "Flow Launcher's settings were not found.";
    return std::format("Taken over: {} aliases, {} of {} programs kept on top{}.", flow.aliases.size(), pins,
        flow.pins.size(), flow.font.empty() ? "" : ", the font " + flow.font);
}

std::vector<Session::ExtensionInfo> Session::extensions() const {
    std::vector<ExtensionInfo> all;
    for (const auto& [name, folder] : findExtensions(extensionFolders())) {
        const auto setting = config_.extensions.find(name);
        ExtensionInfo info{.name = name, .on = setting == config_.extensions.end() || setting->second != "false",
            .own = folder.parent_path() == folders_.data / L"extensions"};
        std::error_code error;
        info.bundled = !info.own || std::filesystem::exists(folders_.extensions / folder.filename() / L"init.lua", error);
        std::ifstream file(folder / L"init.lua");
        const auto keyword = [&](std::string was, std::string now) {
            const auto other = std::ranges::find_if(
                commands_, [&](const auto& command) { return command.keyword == now && command.extension != name; });
            info.keywords.push_back({std::move(was), std::move(now), other == commands_.end() ? "" : other->extension});
        };
        for (const ExtensionCommand& command : commands_) {
            if (command.extension == name && !command.keyword.empty())
                keyword(command.was.empty() ? command.keyword : command.was, command.keyword);
        }
        if (info.on)
            std::ranges::copy_if(options_, std::back_inserter(info.options),
                [&](const auto& option) { return option.extension == name; });
        // One that is switched off is not run, so its file says it.
        const bool known = !info.keywords.empty();
        std::string line;
        bool about = true;
        while (std::getline(file, line)) {
            const size_t start = line.find_first_not_of("- ");
            about = about && line.starts_with("--") && start != std::string::npos;
            if (about)
                info.about += (info.about.empty() ? "" : " ") + line.substr(start);
            else if (known)
                break;
            constexpr std::string_view command = ".command(\"";
            if (const size_t at = line.find(command); at != std::string::npos && line.find_first_of(" (") > at) {
                const std::string_view word = std::string_view(line).substr(at + command.size());
                if (const size_t end = word.find('"'); end != std::string_view::npos && !word.contains('%'))
                    keyword(std::string(word.substr(0, end)), std::string(word.substr(0, end)));
            }
        }
        all.push_back(std::move(info));
    }
    return all;
}

void Session::nameKeyword(const std::string& extension, const std::string& was, const std::string& now) {
    std::map<std::string, std::string> words;
    for (const ExtensionCommand& command : commands_) {
        if (command.extension == extension && !command.was.empty())
            words[command.was] = command.keyword;
    }
    if (now.empty() || now == was)
        words.erase(was);
    else
        words[was] = now;
    choose("option:" + extension + ":keywords", words.empty() ? std::nullopt : std::optional(jsonOf(words)));
}

std::string Session::renamed(std::string query) const {
    const std::string word = splitCommand(query).first;
    if (word.empty() || std::ranges::contains(commands_, word, &ExtensionCommand::keyword))
        return query;
    const auto command = std::ranges::find(commands_, word, &ExtensionCommand::was);
    if (command != commands_.end())
        query.replace(query.find_first_not_of(' '), word.size(), command->keyword);
    return query;
}

std::optional<std::string> Session::modify(const std::string& extension) {
    const std::filesystem::path from = folders_.extensions / toWide(extension), to = folderOf(extension);
    std::error_code error;
    if (std::filesystem::exists(to, error))
        return std::format("There is a folder {} already.", toUtf8(to.wstring()));
    std::filesystem::create_directories(to.parent_path(), error);
    std::filesystem::copy(from, to, std::filesystem::copy_options::recursive, error);
    if (error) {
        // Half of one would count in its place. This made the folder, so nothing of the owner's is in it.
        std::error_code ignored;
        std::filesystem::remove_all(to, ignored);
        return std::format("{} could not be copied: {}", extension, error.message());
    }
    stamp_ = dataStamp();
    startExtensionsSoon();
    return std::nullopt;
}

std::optional<std::string> Session::revert(const std::string& extension) {
    std::error_code error;
    if (!std::filesystem::exists(folders_.extensions / toWide(extension) / L"init.lua", error))
        return std::format("No {} came with Glint.", extension);
    if (!recycle(toUtf8(folderOf(extension).make_preferred().wstring())))
        return std::format("Your {} could not be moved to the recycle bin.", extension);
    stamp_ = dataStamp();
    startExtensionsSoon();
    return std::nullopt;
}

} // namespace launcher
