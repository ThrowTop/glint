#include "BuildInfo.h"
#include "app/aui_log.h"
#include "app/panel.h"
#include "app/pick.h"
#include "app/settings_window.h"
#include "core/log.h"
#include "platform/windows_command.h"
#include "platform/windows_folders.h"
#include "platform/windows_startup.h"
#include "platform/windows_winrt.h"

#include <windows.h>

#include <string>

using namespace aui;

namespace {

launcher::PanelModel* model = nullptr;

struct LauncherApp : App<LauncherApp> {
    void body() {
        Window("Glint", "launcher", [] { View<launcher::Panel>({.model = model}); })
            .windowStyle(WindowStyle::Plain)
            .windowLevel(WindowLevel::Floating)
            .windowGlassBackdrop(WindowGlassBackdrop::ScreenSnapshot)
            .defaultLaunchBehavior(SceneLaunchBehavior::Suppressed)
            .defaultSize(model->windowSize().width, model->windowSize().height);
        Window("Glint Settings", "settings", [] { View<launcher::SettingsWindow>({.model = model}); })
            .defaultLaunchBehavior(SceneLaunchBehavior::Suppressed)
            .defaultSize(820, 700);
        TrayIcon("Glint", "magnifyingglass", [] {
            Button("Open Glint", [] { model->show(); });
            Divider();
            Button("Settings…", [] { model->openSettings(); });
            Toggle("Open at Login", Binding<bool>([] { return launcher::startsWithWindows(); },
                                        [](bool starts) { launcher::setStartsWithWindows(starts); }));
            Divider();
            Button("Restart Glint", [] { model->restart(); });
            Button("Quit Glint", [] { NSApplication::terminate(); });
        }).primaryAction([] { model->show(); });
    }
};

} // namespace

int main() {
    const launcher::CommandLine line = launcher::readCommandLine(launcher::argumentsOf(GetCommandLineW()));
    switch (line.task) {
    case launcher::Task::help: launcher::say(launcher::usage); return launcher::exitDone;
    case launcher::Task::wrong:
        launcher::say(line.problem + "\n\n" + std::string(launcher::usage), true);
        return launcher::exitError;
    case launcher::Task::run: return launcher::runInLauncher(line.text);
    case launcher::Task::pick: return launcher::pick(line);
    default: break;
    }
    if (line.restarted)
        launcher::waitForTheOneBefore(line.restarted);
    if (!launcher::isOnlyLauncher(line))
        return launcher::exitDone;
    launcher::workInHomeFolder();
    const launcher::Folders folders = launcher::launcherFolders();
    // A trial has one of its own.
    launcher::log::open((GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) ? folders.data : folders.cache) / L"glint.log");
    launcher::log::write(launcher::log::Level::info, "glint", "Glint " GLINT_BUILD_TEXT " started");
    const launcher::AuiLog auiLog;
    launcher::PanelModel panel;
    model = &panel;
    DispatchQueue::main.async([line] {
        const bool asked = line.task != launcher::Task::start;
        model->start(asked || line.background);
        if (asked)
            model->request({.task = line.task, .text = line.text});
        // Nothing else would tell.
        if (line.restarted)
            launcher::notify("Glint", "Restarted");
    });
    return LauncherApp::main();
}
