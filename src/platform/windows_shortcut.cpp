#include "platform/windows_shortcut.h"

#include "platform/windows_command.h"
#include "platform/windows_environment.h"

#include <windows.h>

#include <algorithm>
#include <optional>
#include <semaphore>
#include <utility>

namespace launcher {
namespace {

constexpr UINT setMessage =
    WM_APP + 2; // the first value registers the hotkey at the second, or gives it back without one

// What another glint.exe hands over. Its window, when it has one, waits for the answer.
std::optional<Shortcut::Request> read(const COPYDATASTRUCT* data, HWND asks) {
    if (!data || data->dwData != Handover::request || !data->lpData || !data->cbData)
        return std::nullopt;
    const std::string_view all(static_cast<const char*>(data->lpData), data->cbData);
    Shortcut::Request request{.task = static_cast<Task>(all.front())};
    if (all.size() > (request.task == Task::pick ? PickLimits::message + 1 : Handover::longestText))
        return std::nullopt;
    if (request.task == Task::pick) {
        // Here, as making thousands of items ready to be searched would hold up the panel.
        auto list = unpacked(all.substr(1));
        if (!list || !asks)
            return std::nullopt;
        request.pick = std::make_shared<const Pick>(std::move(*list));
    } else {
        request.text = all.substr(1);
    }
    if (request.task != Task::pick && request.task != Task::open && request.task != Task::toggle && request.task != Task::run)
        return std::nullopt;
    if (asks) {
        GetWindowThreadProcessId(asks, &request.process);
        request.answer = [asks](Answer answer, size_t number) {
            PostMessageW(asks, Handover::answerMessage, static_cast<WPARAM>(answer), static_cast<LPARAM>(number));
        };
    }
    return request;
}

LRESULT CALLBACK receive(HWND window, UINT message, WPARAM first, LPARAM second) {
    const auto* requested =
        reinterpret_cast<const std::function<void(Shortcut::Request)>*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (requested && message == WM_HOTKEY) {
        (*requested)({.shortcut = static_cast<size_t>(first)});
        return 0;
    }
    if (requested && message == Handover::showMessage) {
        (*requested)({.task = Task::open});
        return 0;
    }
    if (requested && message == WM_COPYDATA) {
        auto request = read(reinterpret_cast<const COPYDATASTRUCT*>(second), reinterpret_cast<HWND>(first));
        if (!request)
            return FALSE;
        (*requested)(std::move(*request));
        return TRUE;
    }
    // Windows wants this from the thread of the window.
    if (message == setMessage) {
        const auto id = static_cast<int>(first);
        const auto* hotkey = reinterpret_cast<const Hotkey*>(second);
        return hotkey ? RegisterHotKey(window, id, hotkey->modifiers | MOD_NOREPEAT, hotkey->key)
                      : UnregisterHotKey(window, id);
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
            .cbSize = sizeof(WNDCLASSEXW), .lpfnWndProc = receive, .hInstance = instance, .lpszClassName = Handover::className};
        RegisterClassExW(&type);
        const HWND window =
            CreateWindowExW(0, Handover::className, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&requested_));
        window_ = window;
        ready.release();
        const EnvironmentWatch environment; // this thread receives messages, and AppleUIKit's does not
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

std::vector<bool> Shortcut::set(const std::vector<Hotkey>& hotkeys) {
    if (hotkeys == registered_)
        return std::vector<bool>(hotkeys.size(), true);
    const HWND window = static_cast<HWND>(window_);
    for (size_t i = 0; i < given_; ++i)
        SendMessageW(window, setMessage, i, 0);
    std::vector<bool> works;
    for (size_t i = 0; i < hotkeys.size(); ++i)
        works.push_back(SendMessageW(window, setMessage, i, reinterpret_cast<LPARAM>(&hotkeys[i])));
    given_ = hotkeys.size();
    registered_ = std::ranges::contains(works, false) ? std::vector<Hotkey>() : hotkeys;
    return works;
}

void earnForeground() {
    // Windows lets the program come to the front that made the last input. This one moves the mouse by nothing: no key,
    // so what is typed or held elsewhere stays as it is.
    INPUT nothing{.type = INPUT_MOUSE, .mi = {.dwFlags = MOUSEEVENTF_MOVE}};
    SendInput(1, &nothing, sizeof(nothing));
}

} // namespace launcher
