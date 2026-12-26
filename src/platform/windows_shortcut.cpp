#include "platform/windows_shortcut.h"

#include <windows.h>

#include <utility>

namespace launcher {
namespace {

constexpr wchar_t className[] = L"launcher.shortcut";
constexpr UINT showMessage = WM_APP + 1;
constexpr int hotkeyId = 1;

LRESULT CALLBACK receive(HWND window, UINT message, WPARAM first, LPARAM second) {
    const auto* requested =
        reinterpret_cast<const std::function<void(Shortcut::Request)>*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (requested && message == WM_HOTKEY) {
        (*requested)(Shortcut::Request::toggle);
        return 0;
    }
    if (requested && message == showMessage) {
        (*requested)(Shortcut::Request::show);
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

} // namespace

Shortcut::Shortcut(std::function<void(Request)> requested) : requested_(std::move(requested)) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    const WNDCLASSEXW type{
        .cbSize = sizeof(WNDCLASSEXW), .lpfnWndProc = receive, .hInstance = instance, .lpszClassName = className};
    RegisterClassExW(&type);
    window_ = CreateWindowExW(0, className, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    SetWindowLongPtrW(static_cast<HWND>(window_), GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&requested_));
}

Shortcut::~Shortcut() {
    set({});
    DestroyWindow(static_cast<HWND>(window_));
}

bool Shortcut::set(std::optional<Hotkey> hotkey) {
    if (hotkey == registered_)
        return true;
    const HWND window = static_cast<HWND>(window_);
    if (registered_)
        UnregisterHotKey(window, hotkeyId);
    registered_.reset();
    if (hotkey && RegisterHotKey(window, hotkeyId, hotkey->modifiers | MOD_NOREPEAT, hotkey->key))
        registered_ = hotkey;
    return registered_ == hotkey;
}

bool isOnlyLauncher() {
    // Kept until the process ends.
    if (CreateMutexW(nullptr, FALSE, L"Local\\launcher.running") && GetLastError() != ERROR_ALREADY_EXISTS)
        return true;
    // The other one can still be starting.
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (const HWND other = FindWindowExW(HWND_MESSAGE, nullptr, className, nullptr)) {
            DWORD process = 0;
            GetWindowThreadProcessId(other, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(other, showMessage, 0, 0);
            break;
        }
        Sleep(50);
    }
    return false;
}

} // namespace launcher
