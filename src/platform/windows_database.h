#pragma once

#include <stop_token>
#include <string>
#include <variant>
#include <vector>

namespace launcher {

using DatabaseValue = std::variant<std::monostate, double, std::string>;

struct DatabaseAnswer {
    std::vector<std::string> columns;
    std::vector<std::vector<DatabaseValue>> rows; // 10000 at most
    std::string error;
};

// Asks an SQLite file, with the values for "?1" and so on. It is only read, also while another program has it locked; what
// that program is just writing can be missing.
DatabaseAnswer askDatabase(
    const std::string& file, const std::string& question, const std::vector<std::string>& values, std::stop_token stop);

} // namespace launcher
