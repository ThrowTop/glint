#pragma once

#include "core/config.h"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace launcher {

// What Flow Launcher knows of its owner and this launcher can use.
struct FlowSettings {
    std::vector<Alias> aliases;
    std::string font;
    // The queries for which programs are kept on top, by their titles.
    std::vector<std::pair<std::string, std::string>> pins;
};

// From Flow's Settings folder. What cannot be read is left out.
FlowSettings readFlow(const std::filesystem::path& folder);

} // namespace launcher
