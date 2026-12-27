#include "platform/windows_index.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>
#include <propkey.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cwctype>
#include <optional>
#include <string_view>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;

// Two properties of apps that the SDK's headers leave out: System.AppUserModel.PackageFullName and HostEnvironment.
constexpr GUID appUserModel = {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
constexpr PROPERTYKEY packageFullName = {appUserModel, 21};
constexpr PROPERTYKEY hostEnvironment = {appUserModel, 14};

std::wstring take(PWSTR text) {
    std::wstring result = text ? text : L"";
    CoTaskMemFree(text);
    return result;
}

std::wstring displayName(IShellItem2* item, SIGDN form) {
    PWSTR text = nullptr;
    return SUCCEEDED(item->GetDisplayName(form, &text)) ? take(text) : std::wstring();
}

std::wstring property(IShellItem2* item, const PROPERTYKEY& key) {
    PWSTR text = nullptr;
    return SUCCEEDED(item->GetString(key, &text)) ? take(text) : std::wstring();
}

std::wstring lowercase(std::wstring_view text) {
    std::wstring result(text);
    std::ranges::transform(result, result.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return result;
}

bool isExtra(std::wstring_view title, std::wstring_view target) {
    constexpr std::array endings = {L".chm", L".url", L".htm", L".html", L".txt", L".pdf", L".rtf", L".md"};
    const std::wstring smallTarget = lowercase(target);
    return lowercase(title).starts_with(L"uninstall") || smallTarget.starts_with(L"http:") ||
           smallTarget.starts_with(L"https:") ||
           std::ranges::any_of(endings, [&](const wchar_t* ending) { return smallTarget.ends_with(ending); });
}

// The program's own name also finds it: "regedit", "mstsc". One word, because spaces separate keywords.
std::wstring programName(std::wstring_view target) {
    const size_t start = target.find_last_of(L'\\');
    const size_t dot = target.find_last_of(L'.');
    if (start == std::wstring_view::npos || dot == std::wstring_view::npos || dot < start)
        return {};
    std::wstring name(target.substr(start + 1, dot - start - 1));
    std::erase(name, L' ');
    return name;
}

std::optional<Item> readApp(IShellItem2* app) {
    const std::wstring title = displayName(app, SIGDN_NORMALDISPLAY);
    const std::wstring name = displayName(app, SIGDN_PARENTRELATIVEPARSING);
    if (title.empty() || name.empty())
        return std::nullopt;
    const std::wstring target = property(app, PKEY_Link_TargetParsingPath);
    Item item;
    item.id = toUtf8(L"shell:AppsFolder\\" + name);
    item.title = toUtf8(title);
    item.kind = isExtra(title, target) ? ItemKind::extra : ItemKind::application;
    if (target.size() > 2 && target[1] == L':' && target[2] == L'\\') {
        item.path = toUtf8(target);
        // With arguments the program is only a host: cmd.exe for a developer prompt, msiexec.exe for an uninstaller.
        if (item.kind == ItemKind::application && property(app, PKEY_Link_Arguments).empty())
            item.keywords = toUtf8(programName(target));
    }
    // What Windows itself offers in the Start menu: not for a game's or website's address, nor for apps confined to a
    // container, whose host environment is 1.
    ULONG environment = 0;
    app->GetUInt32(hostEnvironment, &environment);
    item.version = toUtf8(property(app, packageFullName));
    item.elevates =
        item.kind == ItemKind::application && environment != 1 && (!item.version.empty() || !item.path.empty());
    return item;
}

} // namespace

std::vector<Item> readWindowsIndex() {
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> apps;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&apps))))
        return {};
    std::vector<Item> items;
    ComPtr<IShellItem> next;
    while (apps->Next(1, next.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        ComPtr<IShellItem2> app;
        if (FAILED(next.As(&app)))
            continue;
        if (std::optional<Item> item = readApp(app.Get()))
            items.push_back(std::move(*item));
    }
    if (!items.empty()) {
        items.append_range(settingsPages());
        items.append_range(controlPanel());
    }
    return items;
}

} // namespace launcher
