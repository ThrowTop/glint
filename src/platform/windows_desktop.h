#pragma once

#include <cstdint>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace launcher {

// A window as the taskbar would list it.
struct OpenWindow {
    uint64_t id = 0;
    std::string title;
    std::string program; // the path of its program
    std::string app;     // the app's identity, when it has one: as in Windows' app list
    bool minimized = false;
};

// The front one first.
std::vector<OpenWindow> openWindows();

// Brings a window to the front, also a minimized one.
bool showWindow(uint64_t id);
bool closeWindow(uint64_t id);

std::string clipboardText();
std::vector<std::string> clipboardFiles();

// For what needs the window the owner was in, while the panel stays open: gives it the front, and then takes it back.
// Empty when the panel closes anyway.
using StepAside = std::function<void(bool away)>;

// Presses Ctrl+V in the window the owner was in, once the launcher has gone from the front. False when it stays there.
// With a text that is copied first. One after the other when there are several.
bool pasteIntoFront(std::stop_token stop, const std::string* text = nullptr, const StepAside& aside = {});

// The text selected in the window the owner was in. What was copied before is on the clipboard again afterwards, if it was
// text or files. Empty when nothing is selected or the launcher stays in front.
std::string selectedText(std::stop_token stop, const StepAside& aside = {});
// The same for files, in Explorer and programs like it.
std::vector<std::string> selectedFiles(std::stop_token stop, const StepAside& aside = {});

// "downloads", "desktop", "documents", "pictures", "videos", "music", "home". Empty for others.
std::string knownFolder(const std::string& name);

// The picture on the desktop. Empty when there is only a color.
std::string wallpaperFile();

} // namespace launcher
