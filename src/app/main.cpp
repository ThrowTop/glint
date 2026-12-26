#include "app/panel.h"
#include "platform/windows_actions.h"
#include "platform/windows_shortcut.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"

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
            .defaultSize(layout::width + 2 * layout::margin, layout::fieldHeight +
                                                                 layout::listHeight(model->visibleRows()) +
                                                                 layout::noticeHeight + 2 * layout::margin);
        TrayIcon("Launcher", "magnifyingglass", [] {
            Button("Open Launcher", [] { model->show(); });
            Divider();
            Button("Open Settings Folder", [] {
                launcher::openItem(launcher::toUtf8(model->folders().data.wstring()), launcher::OpenMode::normal);
            });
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
    launcher::PanelModel panel;
    model = &panel;
    DispatchQueue::main.async([] { model->start(); });
    return LauncherApp::main();
}
