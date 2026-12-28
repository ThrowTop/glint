#include "platform/windows_audio.h"

#include "platform/windows_text.h"

#include <initguid.h>
#include <windows.h>

#include <audiopolicy.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <algorithm>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;

struct Com {
    const HRESULT ready = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Com() = default;
    ~Com() {
        if (SUCCEEDED(ready))
            CoUninitialize();
    }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
};

std::string taken(wchar_t* text) {
    std::string result = text ? toUtf8(text) : "";
    CoTaskMemFree(text);
    return result;
}

std::string nameOf(IMMDevice* device) {
    ComPtr<IPropertyStore> properties;
    PROPVARIANT value;
    PropVariantInit(&value);
    std::string name;
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
        SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR)
        name = toUtf8(value.pwszVal);
    PropVariantClear(&value);
    return name;
}

// Calls it with each session, its id and its device. All of them are let go of before COM is.
template <class Function> void eachSession(Function function) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> all;
    UINT deviceCount = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all)) || FAILED(all->GetCount(&deviceCount)))
        return;
    for (UINT i = 0; i < deviceCount; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        int count = 0;
        // One can be pulled out meanwhile, which does not cost the others.
        if (FAILED(all->Item(i, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) ||
            FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count)))
            continue;
        for (int j = 0; j < count; ++j) {
            ComPtr<IAudioSessionControl> control;
            ComPtr<IAudioSessionControl2> session;
            ComPtr<ISimpleAudioVolume> volume;
            wchar_t* id = nullptr;
            if (SUCCEEDED(sessions->GetSession(j, &control)) && SUCCEEDED(control.As(&session)) &&
                SUCCEEDED(control.As(&volume)) && SUCCEEDED(session->GetSessionInstanceIdentifier(&id)))
                function(device.Get(), session.Get(), volume.Get(), taken(id));
        }
    }
}

std::string programOf(uint32_t process) {
    std::string path;
    if (const HANDLE handle = process ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process) : nullptr) {
        wchar_t text[1024];
        DWORD length = 1024;
        if (QueryFullProcessImageNameW(handle, 0, text, &length))
            path = toUtf8({text, length});
        CloseHandle(handle);
    }
    return path;
}

} // namespace

std::vector<AudioSession> audioSessions() {
    std::vector<AudioSession> found;
    const Com com;
    eachSession([&](IMMDevice* device, IAudioSessionControl2* control, ISimpleAudioVolume* volume, std::string id) {
        AudioSessionState state = AudioSessionStateExpired;
        if (FAILED(control->GetState(&state)) || state == AudioSessionStateExpired)
            return;
        AudioSession session{.id = std::move(id), .device = nameOf(device)};
        DWORD process = 0;
        control->GetProcessId(&process);
        session.process = process;
        session.system = control->IsSystemSoundsSession() == S_OK;
        if (!session.system)
            session.path = programOf(process);
        wchar_t* name = nullptr;
        if (SUCCEEDED(control->GetDisplayName(&name)))
            session.name = taken(name);
        // Some name a text in a file instead: "@%SystemRoot%\...,-202".
        if (session.name.starts_with('@')) {
            wchar_t text[256] = L"";
            session.name = SUCCEEDED(SHLoadIndirectString(toWide(session.name).c_str(), text, 256, nullptr)) ? toUtf8(text) : "";
        }
        float level = 1;
        BOOL muted = FALSE;
        volume->GetMasterVolume(&level);
        volume->GetMute(&muted);
        session.volume = level;
        session.muted = muted;
        session.active = state == AudioSessionStateActive;
        found.push_back(std::move(session));
    });
    return found;
}

bool setAudio(const std::vector<std::string>& ids, std::optional<double> volume, std::optional<bool> muted) {
    bool done = false;
    const Com com;
    eachSession([&](IMMDevice*, IAudioSessionControl2*, ISimpleAudioVolume* session, const std::string& id) {
        if (!std::ranges::contains(ids, id))
            return;
        if (volume)
            done = SUCCEEDED(session->SetMasterVolume(static_cast<float>(std::clamp(*volume, 0.0, 1.0)), nullptr)) || done;
        if (muted)
            done = SUCCEEDED(session->SetMute(*muted, nullptr)) || done;
    });
    return done;
}

} // namespace launcher
