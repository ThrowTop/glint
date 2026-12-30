#include "platform/windows_media.h"

#include "core/store.h"
#include "platform/windows_actions.h"
#include "platform/windows_desktop.h"
#include "platform/windows_text.h"
#include "platform/windows_winrt_thread.h"

#include <tlhelp32.h>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>
#include <filesystem>
#include <format>

namespace launcher {
namespace {

using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;

double secondsOf(winrt::Windows::Foundation::TimeSpan time) { return std::chrono::duration<double>(time).count(); }

// Named after what plays, so another song has another file.
std::string keptPicture(const MediaSession& session, const IRandomAccessStreamReference& reference,
    const std::filesystem::path& folder) {
    const size_t name = std::hash<std::string>()(session.app + session.title + session.artist + session.album);
    const std::filesystem::path file = folder / std::format("{:x}.png", name);
    std::error_code error;
    if (std::filesystem::exists(file, error))
        return toUtf8(file.wstring());
    const auto stream = reference.OpenReadAsync().get();
    if (!stream)
        return {};
    const auto size = static_cast<uint32_t>(stream.Size());
    Buffer buffer(size);
    const auto read = stream.ReadAsync(buffer, size, InputStreamOptions::None).get();
    const std::string_view bytes(reinterpret_cast<const char*>(read.data()), read.Length());
    return !bytes.empty() && replaceFile(file, bytes) ? toUtf8(file.wstring()) : "";
}

} // namespace

std::vector<MediaSession> mediaSessions(const std::string& pictureFolder) {
    std::vector<MediaSession> sessions;
    onOwnThread([&] {
        const auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (!manager)
            return;
        const auto front = manager.GetCurrentSession();
        for (const auto& each : manager.GetSessions()) {
            // One can end meanwhile, which does not cost the others.
            try {
                MediaSession session{.app = toUtf8(each.SourceAppUserModelId())};
                session.current = front && front.SourceAppUserModelId() == each.SourceAppUserModelId();
                const auto playback = each.GetPlaybackInfo();
                const auto line = each.GetTimelineProperties();
                const auto about = each.TryGetMediaPropertiesAsync().get();
                // As long as a program has not told what it plays.
                if (!playback || !line || !about)
                    continue;
                session.playing = playback.PlaybackStatus() ==
                                  GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                session.position = secondsOf(line.Position() - line.StartTime());
                session.duration = secondsOf(line.EndTime() - line.StartTime());
                if (line.LastUpdatedTime().time_since_epoch().count() > 0)
                    session.told = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                        winrt::clock::to_sys(line.LastUpdatedTime()));
                // Programs tell the position now and then, not all the time.
                if (session.playing && line.LastUpdatedTime().time_since_epoch().count() > 0)
                    session.position += secondsOf(winrt::clock::now() - line.LastUpdatedTime());
                session.position = std::clamp(session.position, 0.0, std::max(session.duration, 0.0));
                session.title = toUtf8(about.Title());
                session.artist = toUtf8(about.Artist());
                session.album = toUtf8(about.AlbumTitle());
                sessions.push_back(session);
                if (const auto picture = about.Thumbnail())
                    sessions.back().picture = keptPicture(session, picture, toWide(pictureFolder));
            } catch (const winrt::hresult_error&) {
            }
        }
    });
    return sessions;
}

bool openPlayer(const std::string& app, const std::string& title) {
    const std::wstring wanted = toWide(app);
    const auto is = [&](const std::string& name) { return _wcsicmp(toWide(name).c_str(), wanted.c_str()) == 0; };
    const OpenWindow* best = nullptr;
    const std::vector<OpenWindow> windows = openWindows();
    for (const OpenWindow& window : windows) {
        if (!is(window.app) && !is(window.program.substr(window.program.find_last_of('\\') + 1)))
            continue;
        const bool names = !title.empty() && window.title.contains(title);
        if (!best || names)
            best = &window;
        if (names)
            break;
    }
    if (best)
        return showWindow(best->id);
    if (!app.ends_with(".exe"))
        return openItemAndWait("shell:AppsFolder\\" + app, OpenMode::normal);
    std::string path;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{.dwSize = sizeof(entry)};
    for (BOOL more = Process32FirstW(all, &entry); more && path.empty(); more = Process32NextW(all, &entry)) {
        if (_wcsicmp(entry.szExeFile, wanted.c_str()) != 0)
            continue;
        if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID)) {
            wchar_t text[1024];
            DWORD length = 1024;
            if (QueryFullProcessImageNameW(process, 0, text, &length))
                path = toUtf8({text, length});
            CloseHandle(process);
        }
    }
    CloseHandle(all);
    return !path.empty() && openItemAndWait(path, OpenMode::normal);
}

bool controlMedia(const std::string& app, std::string_view action, double value) {
    bool done = false;
    onOwnThread([&] {
        const auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (!manager)
            return;
        const winrt::hstring wanted(toWide(app));
        for (const auto& each : manager.GetSessions()) {
            if (each.SourceAppUserModelId() != wanted)
                continue;
            if (action == "toggle")
                done = each.TryTogglePlayPauseAsync().get();
            else if (action == "next")
                done = each.TrySkipNextAsync().get();
            else if (action == "previous")
                done = each.TrySkipPreviousAsync().get();
            else if (action == "stop")
                done = each.TryStopAsync().get();
            else if (action == "seek")
                done = each.TryChangePlaybackPositionAsync(static_cast<int64_t>(value * 10'000'000)).get();
            return;
        }
    });
    return done;
}

} // namespace launcher
