#include "app/panel.h"
#include "app/settings_window.h"
#include "platform/windows_shortcut.h"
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
    const bool restarted = launcher::waitForTheOneBefore();
    const std::string query = launcher::queryOf(GetCommandLineW());
    if (!launcher::isOnlyLauncher(query))
        return 0;
    launcher::workInHomeFolder();
    launcher::PanelModel panel;
    model = &panel;
    DispatchQueue::main.async([restarted, query] {
        model->start();
        if (!query.empty())
            model->request({.show = true, .query = query});
        // Nothing else would tell.
        if (restarted)
            launcher::notify("Glint", "Restarted");
    });
    return LauncherApp::main();
}
