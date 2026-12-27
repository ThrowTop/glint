#include "app/panel.h"
#include "app/settings_window.h"
#include "platform/windows_shortcut.h"
#include "platform/windows_startup.h"

using namespace aui;

namespace {

launcher::PanelModel* model = nullptr;

struct LauncherApp : App<LauncherApp> {
    void body() {
        namespace layout = launcher::layout;
        Window("Launcher", "launcher", [] { View<launcher::Panel>({.model = model}); })
            .windowStyle(WindowStyle::Plain)
            .windowLevel(WindowLevel::Floating)
            .windowGlassBackdrop(WindowGlassBackdrop::ScreenSnapshot)
            .defaultLaunchBehavior(SceneLaunchBehavior::Suppressed)
            .defaultSize(layout::width + layout::previewWidth + 2 * layout::margin,
                layout::fieldHeight + layout::listHeight(model->visibleRows()) + layout::noticeHeight +
                    2 * layout::margin);
        Window("Launcher Settings", "settings", [] { View<launcher::SettingsWindow>({.model = model}); })
            .defaultLaunchBehavior(SceneLaunchBehavior::Suppressed)
            .defaultSize(760, 560);
        TrayIcon("Launcher", "magnifyingglass", [] {
            Button("Open Launcher", [] { model->show(); });
            Divider();
            Button("Settings…", [] { model->openSettings(); });
            Toggle("Open at Login", Binding<bool>([] { return launcher::startsWithWindows(); },
                                        [](bool starts) { launcher::setStartsWithWindows(starts); }));
            Divider();
            Button("Quit Launcher", [] { NSApplication::terminate(); });
        }).primaryAction([] { model->show(); });
    }
};

} // namespace

int main() {
    if (!launcher::isOnlyLauncher())
        return 0;
    launcher::workInHomeFolder();
    launcher::PanelModel panel;
    model = &panel;
    DispatchQueue::main.async([] { model->start(); });
    return LauncherApp::main();
}
