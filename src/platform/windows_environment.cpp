#include "platform/windows_environment.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <userenv.h>

#include <string_view>
#include <utility>

namespace launcher {
namespace {

constexpr wchar_t className[] = L"glint.environment";
constexpr UINT refreshMessage = WM_APP + 1;

LRESULT CALLBACK receive(HWND window, UINT message, WPARAM first, LPARAM second) {
    auto* const watch = reinterpret_cast<EnvironmentWatch*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (watch && message == WM_SETTINGCHANGE && second &&
        std::wstring_view(reinterpret_cast<const wchar_t*>(second)) == L"Environment") {
        watch->announced();
        return 0;
    }
    if (watch && message == refreshMessage) {
        watch->refresh();
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

std::optional<std::wstring> variable(const std::wstring& name) {
    std::wstring value(256, L'\0');
    while (true) {
        SetLastError(ERROR_SUCCESS);
        const DWORD size = GetEnvironmentVariableW(name.c_str(), value.data(), static_cast<DWORD>(value.size()));
        if (!size && GetLastError() == ERROR_ENVVAR_NOT_FOUND)
            return std::nullopt;
        const bool all = size < value.size();
        value.resize(size);
        if (all)
            return value;
    }
}

} // namespace

bool VariableNameOrder::operator()(const std::wstring& a, const std::wstring& b) const {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
}

void expandVariables(Environment& variables) {
    // What is filled in can have names in it too. Not without end: two can name each other.
    bool changed = true;
    for (int round = 0; changed && round < 4; ++round) {
        changed = false;
        for (auto& [name, value] : variables) {
            size_t start = value.find(L'%');
            while (start != std::wstring::npos) {
                const size_t end = value.find(L'%', start + 1);
                if (end == std::wstring::npos)
                    break;
                const auto other = variables.find(value.substr(start + 1, end - start - 1));
                if (other == variables.end() || &other->second == &value) {
                    start = end; // which can begin the next name
                    continue;
                }
                value.replace(start, end - start + 1, other->second);
                changed = true;
                start = value.find(L'%', start + other->second.size());
            }
        }
    }
}

Environment windowsEnvironment() {
    Environment result;
    HANDLE user = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &user))
        return result;
    void* block = nullptr;
    if (CreateEnvironmentBlock(&block, user, FALSE)) {
        for (const wchar_t* at = static_cast<const wchar_t*>(block); *at;) {
            const std::wstring_view line = at;
            // One that begins with "=" is the folder of a drive.
            if (const size_t end = line.find(L'=', 1); end != std::wstring_view::npos && line.front() != L'=')
                result.insert_or_assign(std::wstring(line.substr(0, end)), std::wstring(line.substr(end + 1)));
            at += line.size() + 1;
        }
        DestroyEnvironmentBlock(block);
    }
    CloseHandle(user);
    // Windows leaves some as they are, such as %ProgramFiles% in PSModulePath and %HOMEDRIVE%; Explorer fills them in.
    expandVariables(result);
    return result;
}

// Windows keeps its functions for one variable apart from each other and from starting a program, so other threads always
// read a whole value.
void takeEnvironment(const Environment& before, const Environment& now) {
    const auto own = [](const std::wstring& name) {
        return CompareStringOrdinal(name.c_str(), -1, L"GLINT_DATA", -1, TRUE) == CSTR_EQUAL;
    };
    for (const auto& [name, value] : now)
        if (!own(name) && variable(name) != value)
            SetEnvironmentVariableW(name.c_str(), value.c_str());
    for (const auto& [name, value] : before)
        if (!own(name) && !now.contains(name))
            SetEnvironmentVariableW(name.c_str(), nullptr);
}

std::optional<std::string> environmentVariable(const std::string& name) {
    const std::optional<std::wstring> value = variable(toWide(name));
    return value ? std::optional(toUtf8(*value)) : std::nullopt;
}

EnvironmentWatch::EnvironmentWatch(std::function<Environment()> read) : read_(std::move(read)), before_(read_()) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    const WNDCLASSEXW type{
        .cbSize = sizeof(WNDCLASSEXW), .lpfnWndProc = receive, .hInstance = instance, .lpszClassName = className};
    RegisterClassExW(&type);
    const HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, className, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    window_ = window;
}

EnvironmentWatch::~EnvironmentWatch() { DestroyWindow(static_cast<HWND>(window_)); }

// Whoever announces it waits for the answer, and an installer does it several times in a row.
void EnvironmentWatch::announced() {
    if (!waiting_)
        waiting_ = PostMessageW(static_cast<HWND>(window_), refreshMessage, 0, 0);
}

void EnvironmentWatch::refresh() {
    waiting_ = false;
    Environment now = read_();
    if (now.empty())
        return;
    takeEnvironment(before_, now);
    before_ = std::move(now);
}

} // namespace launcher
