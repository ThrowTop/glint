#include "platform/windows_index.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <algorithm>
#include <string>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;

struct Known {
    const char* id;
    const char* keywords;
};

// By the identifiers at the end of their paths, as the names are in Windows' language.
constexpr Known known[] = {
    {"{F2DDFC82-8F12-4CDD-B7DC-D4FE1425AA4D}", "audio advanced playback recording devices speakers microphone mmsys"},
    {"{025A5937-A6BE-4686-A844-36FE4BEC8B6D}", "energy plan sleep lid powercfg"},
    {"{1206F5F1-0569-412C-8FEC-3204630DFB70}", "passwords vault"},
    {"{4026492F-2F69-46B8-B9BF-5654FC07E423}", "rules ports"},
    {"{60632754-C523-4B62-B45C-4172DA012619}", "password uac"},
    {"{62D8ED13-C9D0-4CE8-A914-47DD628FB1B0}", "language format number date currency locale intl"},
    {"{6C8EEC18-8D75-41B2-A177-8831D59D2D50}", "pointer cursor acceleration precision main"},
    {"{6DFD7C5C-2451-11D3-A299-00C04F8EF6AF}", "folder hidden files extensions"},
    {"{725BE8F7-668E-4C7B-8F90-46BDB0936430}", "repeat rate delay"},
    {"{74246BFC-4C96-11D0-ABEF-0020AF6B0B7A}", "drivers hardware devmgmt"},
    {"{7B81BE6A-CE2B-4676-A29E-EB907A5126C5}", "uninstall remove installed updates appwiz"},
    {"{87D66A43-7B11-4A28-9811-C86EE395ACF7}", "search"},
    {"{8E908FC9-BECC-40F6-915B-F4CA0E70D03D}", "ethernet wifi adapter internet"},
    {"{A3DD4F92-658A-410F-84FD-6FBBBEF2FFFE}", "proxy certificates security zones inetcpl"},
    {"{A8A91A66-3A7D-4424-8D24-04E180695C7A}", "bluetooth hardware"},
    {"{B2C761C6-29BC-4F19-9251-E6195265BAF1}", "icc profile display monitor"},
    {"{E2E7934B-DCE5-43C4-9576-7FE4F75E7480}", "clock timezone time internet timedate"},
};

// These only open a page of Windows' settings, one has no name, and Windows Tools is among the apps.
constexpr const char* leftOut[] = {
    "{0DF44EAA-FF21-4412-828E-260A8728E7F1}", // Taskbar and Navigation
    "{17CD9488-1228-4B2F-88CE-4298E93E0966}", // Default Programs
    "{36EEF7DB-88AD-4E81-AD49-0E313F0C35F8}", // Windows Update
    "{98F2AB62-0E29-4E4C-8EE7-B542E66740B1}",
    "{BB06C0E4-D293-4F75-8A90-CB05B6477EEE}", // System
    "{C58C4893-3BE0-4B45-ABB5-A63E4B8C8651}", // Troubleshooting
    "{D20EA4E1-3957-11D2-A40B-0C5020524153}", // Windows Tools
};

struct Dialog {
    const wchar_t* file; // in System32
    const char* title;
    const char* keywords;
};

// What the Control Panel itself does not list. In English, like the settings pages.
constexpr Dialog dialogs[] = {
    {L"ncpa.cpl", "Network Connections", "adapter ethernet wifi lan ip dns"},
    {L"joy.cpl", "Game Controllers", "gamepad joystick calibrate"},
    {L"sysdm.cpl", "System Properties", "computer name domain workgroup rename"},
    {L"SystemPropertiesAdvanced.exe", "Advanced System Settings", "environment variables performance profiles sysdm"},
    {L"SystemPropertiesPerformance.exe", "Performance Options", "visual effects virtual memory pagefile"},
    {L"SystemPropertiesProtection.exe", "System Protection", "restore point"},
    {L"SystemPropertiesRemote.exe", "Remote Properties", "assistance desktop rdp"},
    {L"OptionalFeatures.exe", "Windows Features", "optional turn on off hyper-v"},
};

std::string nameOf(IShellItem* item, SIGDN form) {
    PWSTR text = nullptr;
    if (FAILED(item->GetDisplayName(form, &text)))
        return {};
    std::string name = toUtf8(text);
    CoTaskMemFree(text);
    return name;
}

} // namespace

std::vector<Item> controlPanel() {
    std::vector<Item> items;
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> all;
    if (SUCCEEDED(SHCreateItemFromParsingName(
            L"shell:::{21EC2020-3AEA-1069-A2DD-08002B30309D}", nullptr, IID_PPV_ARGS(&folder))) &&
        SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&all)))) {
        ComPtr<IShellItem> next;
        while (all->Next(1, next.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
            const std::string title = nameOf(next.Get(), SIGDN_NORMALDISPLAY);
            const std::string path = nameOf(next.Get(), SIGDN_DESKTOPABSOLUTEPARSING);
            if (title.empty() || !path.starts_with("::") ||
                std::ranges::any_of(leftOut, [&](const char* id) { return path.ends_with(id); }))
                continue;
            const auto words = std::ranges::find_if(known, [&](const Known& each) { return path.ends_with(each.id); });
            items.push_back({.id = "shell:" + path,
                .title = title,
                .keywords = words == std::end(known) ? "" : words->keywords,
                .kind = ItemKind::control});
        }
    }
    wchar_t system[MAX_PATH];
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    for (const Dialog& dialog : dialogs) {
        const std::wstring file = std::wstring(system, length) + L"\\" + dialog.file;
        if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES)
            items.push_back(
                {.id = toUtf8(file), .title = dialog.title, .keywords = dialog.keywords, .kind = ItemKind::control});
    }
    return items;
}

} // namespace launcher
