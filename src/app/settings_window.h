#pragma once

#include "app/panel_model.h"

namespace launcher {

// What config.lua can say, to click. A setting that config.lua gives cannot be changed here.
struct SettingsWindow {
    struct Props {
        PanelModel* model;
        bool operator==(const Props&) const = default;
    } props;
    enum class Page { general, look, shortcuts, aliases, extensions, log };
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
    aui::State<bool> choosingFont = false;
    aui::State<std::string> wantedFont;
    aui::State<bool> choosingEmoji = false;
    aui::State<std::string> emojiProblem; // of the chosen file
    aui::FocusState<bool> findingFont;
    aui::State<std::string> expanded; // the extension whose settings are shown
    aui::State<std::string> led; // the one that the panel led to, until another is looked at
    struct Problem {
        std::string extension, text;
        bool operator==(const Problem&) const = default;
    };
    aui::State<Problem> extensionProblem;
    // The setting that a file or folder is chosen for, by its place.
    struct Place {
        size_t extension = 0, option = 0;
        bool operator==(const Place&) const = default;
    };
    aui::State<Place> choosingFor;
    aui::State<bool> choosingPlace = false, choosingFile = false;
    aui::FocusState<std::string> recorder;
    aui::Environment<&aui::EnvironmentValues::appearsActive> appearsActive;

    void body();

private:
    void general();
    void look();
    void fonts();
    void shortcuts();
    void keyButton(const Recording& key, const std::string& title);
    void keys(const std::string& place, const std::string& use, const std::string& title, const std::string& about);
    void aliases();
    void extensions(aui::ScrollViewProxy scroll);
    void extension(size_t index, aui::ScrollViewProxy scroll);
    void option(size_t extension, size_t index);
    bool record(const aui::KeyPress& press);
    void stopRecording();
};

} // namespace launcher
