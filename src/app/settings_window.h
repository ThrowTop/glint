#pragma once

#include "app/panel_model.h"

namespace launcher {

// What config.lua can say, to click. A setting that config.lua gives cannot be changed here.
struct SettingsWindow {
    struct Props {
        PanelModel* model;
        bool operator==(const Props&) const = default;
    } props;
    enum class Page { general, look, shortcuts, aliases, extensions };
    // The key that is waited for: "hotkey" for the panel's own, "key:" for one in it or "hotkey:" for one everywhere, with
    // the key it replaces and what it does.
    struct Recording {
        std::string place, before, use;
        bool operator==(const Recording&) const = default;
        std::string id() const { return place + before + "\n" + use; }
    };
    aui::State<Page> page = Page::general;
    aui::State<Recording> recording;
    aui::State<std::string> replaced; // what a key did before it was given something else
    aui::State<std::string> newUse;
    aui::State<bool> newEverywhere = true;
    aui::State<bool> choosingFolder = false;
    aui::State<std::string> folderProblem, exported;
    aui::State<std::string> alias, target, imported;
    aui::State<std::string> wanted; // in the extensions
    aui::FocusState<std::string> recorder;
    aui::Environment<&aui::EnvironmentValues::appearsActive> appearsActive;

    void body();

private:
    void general();
    void look();
    void shortcuts();
    void keyButton(const Recording& key, const std::string& title);
    void keys(const std::string& place, const std::string& use, const std::string& title, const std::string& about);
    void aliases();
    void extensions();
    bool record(const aui::KeyPress& press);
    void stopRecording();
};

} // namespace launcher
