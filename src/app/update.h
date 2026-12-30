#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>

// Updates from Glint's releases on GitHub. A newer installer is downloaded into a folder and waits there until the owner
// restarts; then it runs silently, puts the new version in place and starts it (installer/glint.iss).
namespace launcher {

using Version = std::array<int, 3>;
std::optional<Version> versionOf(std::string_view text); // "1.2.3" or "v1.2.3", nothing else

// The page that says what is new in it.
std::string pageOf(std::string_view version);

// Whether the installer put this program here. Any other copy, such as a build, never updates itself.
bool isInstalled();

struct Release {
    std::string version;
    std::string address; // of its installer; empty when it has none that can be used
    std::string sha256;  // lower case
    size_t size = 0;
};
// From GitHub's answer about the latest release.
std::optional<Release> readRelease(std::string_view json);

struct UpdateResult {
    std::string version; // is ready in the folder; empty when there is nothing newer
    std::string problem;
};
// Asks GitHub and downloads what is newer than this version. Waits.
UpdateResult getUpdate(const std::filesystem::path& folder, std::string_view current, std::stop_token stop = {});

// When GitHub was last asked with success, in seconds since 1970; 0 for never.
int64_t lastUpdateCheck(const std::filesystem::path& folder);

struct UpdateState {
    std::string ready; // the version that waits in the folder
    bool updated = false; // this version is one that waited there: told once
};
// For the start. Removes what is no longer needed.
UpdateState readUpdate(const std::filesystem::path& folder, std::string_view current);

// Starts the installer that waits, if it still is what was downloaded. Ending this program is for the caller to do.
bool installUpdate(const std::filesystem::path& folder);

// In hex; empty when it cannot be read.
std::string sha256Of(std::string_view content);

} // namespace launcher
