#include "platform/windows_startup.h"

#include <windows.h>

#include <string>

namespace launcher {
namespace {

constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t valueName[] = L"launcher";

std::wstring command() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return L"\"" + path + L"\"";
}

} // namespace

bool startsWithWindows() {
    std::wstring value(32768, L'\0');
    DWORD bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, runKey, valueName, RRF_RT_REG_SZ, nullptr, value.data(), &bytes))
        return false;
    return command() == value.c_str();
}

bool setStartsWithWindows(bool starts) {
    if (!starts) {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, valueName);
        return !status || status == ERROR_FILE_NOT_FOUND;
    }
    const std::wstring value = command();
    return !RegSetKeyValueW(HKEY_CURRENT_USER, runKey, valueName, REG_SZ, value.c_str(),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

void workInHomeFolder() {
    wchar_t home[MAX_PATH] = L"";
    if (GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH))
        SetCurrentDirectoryW(home);
}

} // namespace launcher
