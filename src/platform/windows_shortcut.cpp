#include "platform/windows_shortcut.h"

#include <windows.h>

#include <semaphore>
#include <utility>

namespace launcher {
namespace {

constexpr wchar_t className[] = L"launcher.shortcut";
constexpr UINT showMessage = WM_APP + 1;
constexpr UINT setMessage = WM_APP + 2; // to the hotkey the first value points to, or to none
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
    // Windows wants this from the thread of the window.
    if (message == setMessage) {
        UnregisterHotKey(window, hotkeyId);
        const auto* hotkey = reinterpret_cast<const Hotkey*>(first);
        return hotkey && RegisterHotKey(window, hotkeyId, hotkey->modifiers | MOD_NOREPEAT, hotkey->key);
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

} // namespace

Shortcut::Shortcut(std::function<void(Request)> requested) : requested_(std::move(requested)) {
    std::binary_semaphore ready{0};
    thread_ = std::thread([this, &ready] {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        const WNDCLASSEXW type{
            .cbSize = sizeof(WNDCLASSEXW), .lpfnWndProc = receive, .hInstance = instance, .lpszClassName = className};
        RegisterClassExW(&type);
        const HWND window =
            CreateWindowExW(0, className, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&requested_));
        window_ = window;
        ready.release();
        MSG message;
        while (window && GetMessageW(&message, nullptr, 0, 0) > 0)
            DispatchMessageW(&message);
    });
    ready.acquire();
}

Shortcut::~Shortcut() {
    PostMessageW(static_cast<HWND>(window_), WM_CLOSE, 0, 0); // which also gives the shortcut back
    thread_.join();
}

bool Shortcut::set(std::optional<Hotkey> hotkey) {
    if (hotkey == registered_)
        return true;
    const WPARAM value = hotkey ? reinterpret_cast<WPARAM>(&*hotkey) : 0;
    const bool registered = SendMessageW(static_cast<HWND>(window_), setMessage, value, 0);
    registered_ = registered ? hotkey : std::nullopt;
    return registered_ == hotkey;
}

bool isOnlyLauncher() {
    // Held until the process ends.
    const HANDLE running = CreateMutexW(nullptr, FALSE, L"Local\\launcher.running");
    bool asked = false;
    // The other one can still be starting, or just be ending: then its window can still be there, but this one gets its
    // place soon after asking.
    for (int left = 40; left > 0; --left) {
        const DWORD waited = WaitForSingleObject(running, 50);
        if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED)
            return true;
        const HWND other = asked ? nullptr : FindWindowExW(HWND_MESSAGE, nullptr, className, nullptr);
        if (!other)
            continue;
        DWORD process = 0;
        GetWindowThreadProcessId(other, &process);
        AllowSetForegroundWindow(process);
        asked = PostMessageW(other, showMessage, 0, 0);
        if (asked)
            left = 20;
    }
    return false;
}

} // namespace launcher
