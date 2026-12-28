#include "platform/windows_desktop.h"

#include "platform/windows_actions.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <appmodel.h>
#include <dwmapi.h>
#include <knownfolders.h>
#include <propkey.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlobj.h>

#include <memory>
#include <mutex>

namespace launcher {
namespace {

HWND handle(uint64_t id) { return reinterpret_cast<HWND>(static_cast<uintptr_t>(id)); }

bool onTaskbar(HWND window) {
    if (!IsWindowVisible(window) || GetWindowTextLengthW(window) == 0)
        return false;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (style & WS_EX_TOOLWINDOW || (GetWindow(window, GW_OWNER) && !(style & WS_EX_APPWINDOW)))
        return false;
    // Windows keeps apps that are not open, and those of other desktops, as cloaked windows.
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return cloaked == 0;
}

// Where Ctrl+C with nothing selected ends the program that runs in it. A terminal inside another program, such as an editor's,
// is not told apart from the rest of its window.
bool isTerminal(HWND window) {
    wchar_t name[64] = L"";
    GetClassNameW(window, name, 64);
    for (const std::wstring_view each : {L"ConsoleWindowClass", L"CASCADIA_HOSTING_WINDOW_CLASS", L"mintty", L"PuTTY",
             L"org.wezfurlong.wezterm"})
        if (name == each)
            return true;
    return false;
}

// Presses Ctrl and a letter in the window the owner was in, once the launcher has gone from the front.
bool pressInFront(WORD letter, std::stop_token stop, const StepAside& aside) {
    const auto held = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    // Keys of the shortcut that chose this would change what the letter means. Shift can stay down, to do it several times.
    const auto released = [&] {
        return !held(VK_MENU) && !held(VK_CONTROL) && !held(VK_LWIN) && !held(VK_RWIN) && !held(VK_RETURN);
    };
    const auto away = [] {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process && process != GetCurrentProcessId();
    };
    bool asked = false;
    for (int waited = 0; !released() || !away(); waited += 5) {
        if (waited >= 2000 || stop.stop_requested())
            return false;
        // Not before: a key that is still held would go on there.
        if (aside && !asked && released()) {
            asked = true;
            aside(true);
        }
        Sleep(5);
    }
    // Copies too, and nothing else.
    if (letter == 'C' && isTerminal(GetForegroundWindow()))
        letter = VK_INSERT;
    std::vector<INPUT> keys;
    const auto add = [&](WORD key, bool down) {
        // Without the flag it would be the 0 of the number pad.
        const DWORD extended = key == VK_INSERT ? KEYEVENTF_EXTENDEDKEY : 0;
        keys.push_back({.type = INPUT_KEYBOARD, .ki = {.wVk = key, .dwFlags = extended | (down ? 0 : KEYEVENTF_KEYUP)}});
    };
    // Lifted for this and down again after it. All at once, so no real key comes between.
    std::vector<WORD> shifts;
    for (const WORD shift : {VK_LSHIFT, VK_RSHIFT})
        if (held(shift))
            shifts.push_back(shift);
    for (const WORD shift : shifts)
        add(shift, false);
    add(VK_CONTROL, true);
    add(letter, true);
    add(letter, false);
    add(VK_CONTROL, false);
    for (const WORD shift : shifts)
        add(shift, true);
    return SendInput(static_cast<UINT>(keys.size()), keys.data(), sizeof(INPUT)) == keys.size();
}

std::string appOf(HWND window, HANDLE process) {
    std::string result;
    IPropertyStore* store = nullptr;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(window, IID_PPV_ARGS(&store)))) {
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &value)) && value.vt == VT_LPWSTR)
            result = toUtf8(value.pwszVal);
        PropVariantClear(&value);
        store->Release();
    }
    wchar_t id[APPLICATION_USER_MODEL_ID_MAX_LENGTH] = L"";
    UINT32 length = APPLICATION_USER_MODEL_ID_MAX_LENGTH;
    if (result.empty() && process && GetApplicationUserModelId(process, &length, id) == ERROR_SUCCESS)
        result = toUtf8(id);
    return result;
}

} // namespace

std::vector<OpenWindow> openWindows() {
    std::vector<OpenWindow> windows;
    EnumWindows(
        [](HWND window, LPARAM into) -> BOOL {
            if (!onTaskbar(window))
                return TRUE;
            DWORD id = 0;
            GetWindowThreadProcessId(window, &id);
            if (id == GetCurrentProcessId())
                return TRUE;
            OpenWindow found{.id = reinterpret_cast<uintptr_t>(window), .minimized = IsIconic(window) != 0};
            wchar_t text[1024] = L"";
            // Asks Windows, not the program, which could hang.
            InternalGetWindowText(window, text, 1024);
            found.title = toUtf8(text);
            const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
            if (process) {
                DWORD length = 1024;
                if (QueryFullProcessImageNameW(process, 0, text, &length))
                    found.program = toUtf8(text);
            }
            found.app = appOf(window, process);
            if (process)
                CloseHandle(process);
            reinterpret_cast<std::vector<OpenWindow>*>(into)->push_back(std::move(found));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&windows));
    return windows;
}

bool showWindow(uint64_t id) {
    const HWND window = handle(id);
    if (!IsWindow(window))
        return false;
    if (IsIconic(window))
        ShowWindowAsync(window, SW_RESTORE);
    return SetForegroundWindow(GetLastActivePopup(window));
}

bool closeWindow(uint64_t id) { return PostMessageW(handle(id), WM_SYSCOMMAND, SC_CLOSE, 0); }

std::string clipboardText() {
    std::string result;
    if (!OpenClipboard(nullptr))
        return result;
    if (const HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto text = static_cast<const wchar_t*>(GlobalLock(data))) {
            result = toUtf8(text);
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return result;
}

namespace {

// The panel comes back however this ends. A moment later, so that what was pressed does not go to it.
struct Return {
    const StepAside& aside;
    ~Return() {
        if (!aside)
            return;
        Sleep(30);
        aside(false);
    }
};

std::mutex pressing; // what one has copied is pasted before the next copies

} // namespace

bool pasteIntoFront(std::stop_token stop, const std::string* text, const StepAside& aside) {
    const std::lock_guard lock(pressing);
    const Return back{aside};
    // No text means the clipboard is already what should be pasted (an entry from the history): just press Ctrl+V.
    if (!text)
        return pressInFront('V', stop, aside);
    // A symbol or a snippet is put on the clipboard only long enough to paste it, out of every history, and then
    // what the owner had copied is put back. So the picker does not take over the clipboard.
    const ClipboardAside keep;
    const std::string hadText = clipboardText();
    const std::vector<std::string> hadFiles = clipboardFiles();
    if (!copyTextApart(*text) || !pressInFront('V', stop, aside))
        return false;
    // The program reads the clipboard a moment after the keys reach it; its own is put back only once it has.
    Sleep(90);
    if (!hadFiles.empty())
        copyFiles(hadFiles);
    else if (!hadText.empty())
        copyText(hadText);
    return true;
}

namespace {

// Copies what is selected in the window the owner was in, reads it, and puts back the text or files that were there.
template <typename Read>
auto copySelection(std::stop_token stop, const StepAside& stepAside, const Read& read) -> decltype(read()) {
    const std::lock_guard lock(pressing);
    const Return back{stepAside};
    const ClipboardAside aside;
    const std::string text = clipboardText();
    const std::vector<std::string> files = clipboardFiles();
    const DWORD number = GetClipboardSequenceNumber();
    if (!pressInFront('C', stop, stepAside))
        return {};
    for (int waited = 0; GetClipboardSequenceNumber() == number; waited += 10) {
        if (waited >= 700 || stop.stop_requested())
            return {};
        Sleep(10);
    }
    // Some programs empty the clipboard first and fill it a moment later.
    auto found = read();
    for (int i = 0; i < 20 && found.empty(); ++i) {
        Sleep(10);
        found = read();
    }
    if (!files.empty())
        copyFiles(files);
    else if (!text.empty())
        copyText(text);
    return found;
}

} // namespace

std::vector<std::string> clipboardFiles() {
    std::vector<std::string> files;
    if (!OpenClipboard(nullptr))
        return files;
    if (const auto drop = static_cast<HDROP>(GetClipboardData(CF_HDROP))) {
        for (UINT i = 0; i < DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0); ++i) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
            path.resize(DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size())));
            files.push_back(toUtf8(path.c_str()));
        }
    }
    CloseClipboard();
    return files;
}

std::string selectedText(std::stop_token stop, const StepAside& aside) { return copySelection(stop, aside, clipboardText); }

std::vector<std::string> selectedFiles(std::stop_token stop, const StepAside& aside) {
    return copySelection(stop, aside, clipboardFiles);
}

std::string wallpaperFile() {
    wchar_t file[MAX_PATH] = {};
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, file, 0);
    return toUtf8(file);
}

std::string knownFolder(const std::string& name) {
    const std::pair<const char*, const KNOWNFOLDERID*> folders[] = {{"downloads", &FOLDERID_Downloads},
        {"desktop", &FOLDERID_Desktop}, {"documents", &FOLDERID_Documents}, {"pictures", &FOLDERID_Pictures},
        {"videos", &FOLDERID_Videos}, {"music", &FOLDERID_Music}, {"home", &FOLDERID_Profile}};
    std::string result;
    for (const auto& [known, id] : folders) {
        if (name != known)
            continue;
        wchar_t* path = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(*id, 0, nullptr, &path)))
            result = toUtf8(path);
        CoTaskMemFree(path);
    }
    return result;
}

} // namespace launcher
