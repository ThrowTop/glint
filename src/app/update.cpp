#include "app/update.h"

#include "core/log.h"
#include "core/store.h"
#include "lua/json.h"
#include "platform/windows_startup.h"
#include "platform/windows_text.h"
#include "platform/windows_web.h"

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <memory>

namespace launcher {
namespace {

constexpr char latest[] = "https://api.github.com/repos/ThrowTop/glint/releases/latest";
constexpr std::string_view downloads = "https://github.com/ThrowTop/glint/releases/download/";
constexpr const wchar_t* readyFile = L"ready.txt"; // the version and the SHA-256 of its installer, in two lines
constexpr const wchar_t* checkedFile = L"checked.txt"; // empty; its time counts

std::string installerOf(std::string_view version) { return std::format("Glint-{}-Setup.exe", version); }

struct Ready {
    std::string version, sha256;
};
std::optional<Ready> readReady(const std::filesystem::path& folder) {
    const auto text = readFile(folder / readyFile);
    if (!text)
        return std::nullopt;
    const size_t end = text->find('\n');
    if (end == text->npos || !versionOf(std::string_view(*text).substr(0, end)))
        return std::nullopt;
    return Ready{text->substr(0, end), text->substr(end + 1)};
}

std::string field(lua_State* state, const char* name) {
    lua_getfield(state, -1, name);
    std::string text = lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : "";
    lua_pop(state, 1);
    return text;
}

UpdateResult failed(std::string problem) {
    log::write(log::Level::warning, "update", problem);
    return {.version = {}, .problem = std::move(problem)};
}

} // namespace

std::optional<Version> versionOf(std::string_view text) {
    if (text.starts_with('v'))
        text.remove_prefix(1);
    Version version{};
    for (size_t i = 0; i < version.size(); ++i) {
        if (i && !text.starts_with('.'))
            return std::nullopt;
        text.remove_prefix(i ? 1 : 0);
        if (text.empty() || text.front() < '0' || text.front() > '9')
            return std::nullopt;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), version[i]);
        if (error != std::errc())
            return std::nullopt;
        text.remove_prefix(static_cast<size_t>(end - text.data()));
    }
    return text.empty() ? std::optional(version) : std::nullopt;
}

std::string pageOf(std::string_view version) {
    return std::format("https://github.com/ThrowTop/glint/releases/tag/v{}", version);
}

bool isInstalled() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    std::error_code error;
    return std::filesystem::exists(std::filesystem::path(path).parent_path() / L"unins000.exe", error);
}

std::optional<Release> readRelease(std::string_view json) {
    const std::unique_ptr<lua_State, void (*)(lua_State*)> owner(luaL_newstate(), lua_close);
    lua_State* const state = owner.get();
    if (!state || !pushJson(state, json) || !lua_istable(state, -1))
        return std::nullopt;
    const std::optional<Version> version = versionOf(field(state, "tag_name"));
    if (!version)
        return std::nullopt;
    // Made from its numbers, because it becomes the name of a file.
    Release release{.version = std::format("{}.{}.{}", (*version)[0], (*version)[1], (*version)[2])};
    lua_getfield(state, -1, "assets");
    for (int i = 1; lua_istable(state, -1) && i <= static_cast<int>(lua_objlen(state, -1)); ++i) {
        lua_rawgeti(state, -1, i);
        if (lua_istable(state, -1) && field(state, "name") == installerOf(release.version)) {
            const std::string address = field(state, "browser_download_url"), digest = field(state, "digest");
            lua_getfield(state, -1, "size");
            release.size = static_cast<size_t>(std::max(lua_tonumber(state, -1), 0.0));
            lua_pop(state, 1);
            // Only what can be checked.
            if (address.starts_with(downloads) && digest.starts_with("sha256:") && digest.size() == 71 && release.size) {
                release.address = address;
                release.sha256 = digest.substr(7);
            }
        }
        lua_pop(state, 1);
    }
    return release;
}

std::string sha256Of(std::string_view content) {
    UCHAR hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(content.data())),
            static_cast<ULONG>(content.size()), hash, sizeof(hash)))
        return "";
    std::string text;
    for (const UCHAR byte : hash)
        text += std::format("{:02x}", byte);
    return text;
}

UpdateResult getUpdate(const std::filesystem::path& folder, std::string_view current, std::stop_token stop) {
    const std::optional<Version> now = versionOf(current);
    if (!now)
        return failed("This version has no number.");
    const WebAnswer answer = fetch({.address = latest, .headers = {{"Accept", "application/vnd.github+json"}}}, stop);
    if (answer.status != 200)
        return failed(answer.status ? std::format("GitHub answered with error {}.", answer.status)
                                    : std::format("GitHub could not be asked: {}.", answer.error));
    const std::optional<Release> release = readRelease(answer.body);
    if (!release)
        return failed("GitHub's answer could not be read.");
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (*versionOf(release->version) <= *now) {
        replaceFile(folder / checkedFile, "");
        return {};
    }
    if (const auto ready = readReady(folder); ready && ready->version == release->version && ready->sha256 == release->sha256) {
        replaceFile(folder / checkedFile, "");
        return {.version = ready->version, .problem = {}};
    }
    if (release->address.empty())
        return failed(std::format("Version {} has no installer that can be checked.", release->version));

    log::write(log::Level::info, "update", std::format("Downloading version {}", release->version));
    const WebAnswer file = fetch({.address = release->address}, stop);
    if (file.status != 200)
        return failed(file.status ? std::format("The download was answered with error {}.", file.status)
                                  : std::format("The download failed: {}.", file.error));
    if (file.body.size() != release->size || sha256Of(file.body) != release->sha256)
        return failed("The download is damaged.");
    // The note goes first and comes last, so it never names what is not whole.
    std::filesystem::remove(folder / readyFile, error);
    if (!replaceFile(folder / installerOf(release->version), file.body) ||
        !replaceFile(folder / readyFile, release->version + "\n" + release->sha256))
        return failed("The download could not be saved.");
    replaceFile(folder / checkedFile, "");
    log::write(log::Level::info, "update", std::format("Version {} is ready", release->version));
    return {.version = release->version, .problem = {}};
}

int64_t lastUpdateCheck(const std::filesystem::path& folder) {
    std::error_code error;
    const auto time = std::filesystem::last_write_time(folder / checkedFile, error);
    return error ? 0 : std::chrono::system_clock::to_time_t(std::chrono::clock_cast<std::chrono::system_clock>(time));
}

UpdateState readUpdate(const std::filesystem::path& folder, std::string_view current) {
    UpdateState state;
    std::optional<Ready> ready = readReady(folder);
    const std::optional<Version> now = versionOf(current);
    std::error_code error;
    if (ready && now && *versionOf(ready->version) <= *now) {
        state.updated = *versionOf(ready->version) == *now;
        std::filesystem::remove(folder / readyFile, error);
        ready.reset();
    }
    if (ready && !std::filesystem::exists(folder / installerOf(ready->version), error))
        ready.reset();
    if (ready)
        state.ready = ready->version;
    // Older installers. The one that has just started this program still runs, and goes the next time.
    for (std::filesystem::directory_iterator each(folder, error), end; !error && each != end; each.increment(error)) {
        const std::string name = toUtf8(each->path().filename().wstring());
        std::error_code ignored;
        if (name.starts_with("Glint-") && name.ends_with("-Setup.exe") && (!ready || name != installerOf(ready->version)))
            std::filesystem::remove(each->path(), ignored);
    }
    return state;
}

bool installUpdate(const std::filesystem::path& folder) {
    const std::optional<Ready> ready = readReady(folder);
    if (!ready)
        return false;
    const std::filesystem::path installer = folder / installerOf(ready->version);
    const auto content = readFile(installer);
    if (!content || sha256Of(*content) != ready->sha256) {
        // So that it is downloaded again.
        std::error_code error;
        std::filesystem::remove(folder / readyFile, error);
        log::write(log::Level::error, "update", "The installer is not what was downloaded.");
        return false;
    }
    log::write(log::Level::info, "update", std::format("Installing version {}", ready->version));
    return startProgram(L"\"" + installer.wstring() + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART");
}

} // namespace launcher
