#pragma once

#include "app/panel_model.h"

namespace launcher {

// What config.lua can say, to click. A setting that config.lua gives cannot be changed here.
struct SettingsWindow {
    struct Props {
        PanelModel* model;
        bool operator==(const Props&) const = default;
    } props;
    enum class Page { general, look, aliases, extensions };
    aui::State<Page> page = Page::general;
    aui::State<bool> recording = false;
    aui::State<bool> choosingFolder = false;
    aui::State<std::string> folderProblem, exported;
    aui::State<std::string> alias, target, imported;
    aui::State<std::string> wanted; // in the extensions
    aui::FocusState<bool> recorder;
    aui::Environment<&aui::EnvironmentValues::appearsActive> appearsActive;

    void body();

private:
    void general();
    void look();
    void aliases();
    void extensions();
    bool record(const aui::KeyPress& press);
    void stopRecording();
};

} // namespace launcher
