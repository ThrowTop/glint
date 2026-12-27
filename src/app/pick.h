#pragma once

#include "core/command_line.h"
#include "core/pick_list.h"

#include <expected>
#include <string>
#include <string_view>

namespace launcher {

// A list of texts and of objects with the fields of an extension's row, and "value" for what is given back.
std::expected<PickInput, std::string> readPickJson(std::string_view text);

// Lets the running launcher show the list on the standard input and writes what was chosen to the standard output.
// Returns the exit code.
int pick(const CommandLine& line);

} // namespace launcher
