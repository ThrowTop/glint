#include "platform/windows_shortcut.h"

#include "platform/windows_environment.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <semaphore>
#include <utility>

namespace launcher {
namespace {

// One for trying things out stands beside the one in use.
const bool trial = GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) > 0;
const wchar_t* const className = trial ? L"glint.trial.shortcut" : L"glint.shortcut";
constexpr UINT showMessage = WM_APP + 1;
constexpr UINT setMessage =
    WM_APP + 2; // the first value registers the hotkey at the second, or gives it back without one

constexpr ULONG_PTR queryData = 0x676C6E74; // of WM_COPYDATA, with a query in UTF-8
constexpr size_t longestQuery = 32 * 1024;

LRESULT CALLBACK receive(HWND window, UINT message, WPARAM first, LPARAM second) {
    const auto* requested =
        reinterpret_cast<const std::function<void(Shortcut::Request)>*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (requested && message == WM_HOTKEY) {
        (*requested)({.shortcut = static_cast<size_t>(first)});
        return 0;
    }
    if (requested && message == showMessage) {
        (*requested)({.show = true});
        return 0;
    }
    if (requested && message == WM_COPYDATA) {
        const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(second);
        if (!data || data->dwData != queryData || !data->lpData || data->cbData > longestQuery)
            return FALSE;
        (*requested)({.show = true, .query = std::string(static_cast<const char*>(data->lpData), data->cbData)});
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
            .cbSize = sizeof(WNDCLASSEXW), .lpfnWndProc = receive, .hInstance = instance, .lpszClassName = className};
        RegisterClassExW(&type);
        const HWND window =
            CreateWindowExW(0, className, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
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

std::string queryOf(const std::wstring& commandLine) {
    int count = 0;
    wchar_t** const arguments = CommandLineToArgvW(commandLine.c_str(), &count);
    std::string query;
    if (arguments && count > 2 && std::wstring_view(arguments[1]) == L"--query")
        query = toUtf8(arguments[2]);
    LocalFree(arguments);
    // The field has one line.
    std::ranges::replace_if(query, [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
    return query.size() > longestQuery ? "" : query;
}

bool isOnlyLauncher(const std::string& query) {
    // Held until the process ends.
    const HANDLE running = CreateMutexW(nullptr, FALSE, trial ? L"Local\\glint.trial.running" : L"Local\\glint.running");
    bool asked = false;
    // The other one can still be starting, or just be ending: then its window can still be there, but this one gets its
    // place soon after asking.
    for (int left = 40; left > 0; --left) {
        // Nearly always another one runs or none, and either is clear at once.
        const DWORD waited = WaitForSingleObject(running, left == 40 ? 0 : 50);
        if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED)
            return true;
        const HWND other = asked ? nullptr : FindWindowExW(HWND_MESSAGE, nullptr, className, nullptr);
        if (!other)
            continue;
        DWORD process = 0;
        GetWindowThreadProcessId(other, &process);
        // The one that was just started may come to the front, and passes that on.
        AllowSetForegroundWindow(process);
        if (!query.empty()) {
            COPYDATASTRUCT data{queryData, static_cast<DWORD>(query.size()), const_cast<char*>(query.data())};
            DWORD_PTR taken = 0;
            if (SendMessageTimeoutW(other, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 1000, &taken) && taken)
                return false;
            continue;
        }
        asked = PostMessageW(other, showMessage, 0, 0);
        if (asked)
            left = 20;
    }
    return false;
}

void earnForeground() {
    // Windows lets the program come to the front that made the last input. This one moves the mouse by nothing: no key,
    // so what is typed or held elsewhere stays as it is.
    INPUT nothing{.type = INPUT_MOUSE, .mi = {.dwFlags = MOUSEEVENTF_MOVE}};
    SendInput(1, &nothing, sizeof(nothing));
}

} // namespace launcher
