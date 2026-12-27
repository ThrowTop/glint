#include "core/command_line.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <utility>

namespace launcher {

const std::string_view usage = R"(Usage: glint.exe [options]

  (none)                     starts Glint, or opens it when it is running
  --query "c "               opens it with this typed
  --toggle                   closes it when it is open, otherwise opens it
  --toggle --query "c "      the same with this typed; when something else is typed, this replaces it
  --run "Left Half"          does what the command or program of this name does, without opening Glint
  --help                     shows this

Exit codes: 0 done, 2 error.
)";

CommandLine readCommandLine(const std::vector<std::string>& arguments) {
    const auto wrong = [](std::string problem) { return CommandLine{.task = Task::wrong, .problem = std::move(problem)}; };
    bool toggle = false, background = false;
    unsigned long restarted = 0;
    std::optional<std::string> query, run;
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::string& name = arguments[i];
        const auto value = [&](std::optional<std::string>& into) {
            if (into || i + 1 == arguments.size())
                return false;
            into = arguments[++i];
            // The field and a name have one line.
            std::ranges::replace_if(*into, [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
            return true;
        };
        if (name == "--help")
            return {.task = Task::help};
        if (name == "--toggle")
            toggle = true;
        else if (name == "--background")
            background = true;
        else if (name == "--query" || name == "--run") {
            if (!value(name == "--run" ? run : query))
                return wrong(name + " needs one text after it.");
        } else if (name == "--restarted" && i + 1 < arguments.size())
            restarted = std::strtoul(arguments[++i].c_str(), nullptr, 10);
        else
            return wrong("Unknown option: " + name);
    }
    if (run) {
        if (toggle || query)
            return wrong("--run stands alone.");
        if (run->empty())
            return wrong("--run needs a name.");
        return {.task = Task::run, .text = *run};
    }
    const std::string text = query.value_or("");
    return {.task = toggle ? Task::toggle : text.empty() ? Task::start : Task::open, .text = text, .background = background, .restarted = restarted};
}

bool toggleCloses(bool shown, std::string_view wanted, std::string_view typed, size_t depth) {
    return shown && (wanted.empty() || (!depth && wanted == typed));
}

} // namespace launcher
