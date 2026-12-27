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
  --pick                     shows the lines of the standard input and writes the chosen one to the standard output
      --prompt "Branch"      in the empty field
      --index                writes its place in the list instead, from 0
      --json                 reads a list of texts or {"title", "subtitle", "icon", "value", "selected", ...} instead of lines
  --help                     shows this

Exit codes: 0 done, 1 nothing chosen, 2 error.
)";

CommandLine readCommandLine(const std::vector<std::string>& arguments) {
    const auto wrong = [](std::string problem) { return CommandLine{.task = Task::wrong, .problem = std::move(problem)}; };
    bool toggle = false, pick = false, json = false, index = false, background = false;
    unsigned long restarted = 0;
    std::optional<std::string> query, run, prompt;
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
        else if (name == "--pick")
            pick = true;
        else if (name == "--json")
            json = true;
        else if (name == "--index")
            index = true;
        else if (name == "--query" || name == "--run" || name == "--prompt") {
            if (!value(name == "--run" ? run : name == "--query" ? query : prompt))
                return wrong(name + " needs one text after it.");
        } else if (name == "--restarted" && i + 1 < arguments.size())
            restarted = std::strtoul(arguments[++i].c_str(), nullptr, 10);
        else
            return wrong("Unknown option: " + name);
    }
    if (pick) {
        if (toggle || query || run)
            return wrong("--pick goes only with --prompt, --index and --json.");
        return {.task = Task::pick, .text = prompt.value_or(""), .json = json, .index = index};
    }
    if (prompt || json || index)
        return wrong("--prompt, --index and --json belong to --pick.");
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
