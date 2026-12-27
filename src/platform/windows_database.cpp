#include "platform/windows_database.h"

#include <windows.h>

#include <winsqlite/winsqlite3.h>

#include <format>
#include <memory>

namespace launcher {
namespace {

struct Close {
    void operator()(sqlite3* database) const { sqlite3_close(database); }
    void operator()(sqlite3_stmt* statement) const { sqlite3_finalize(statement); }
};

// "immutable" leaves the locks alone.
std::string addressOf(const std::string& file) {
    std::string address = "file:///";
    for (const char c : file) {
        if (c == '\\')
            address += '/';
        else if (c == '%' || c == '?' || c == '#')
            address += std::format("%{:02X}", static_cast<unsigned char>(c));
        else
            address += c;
    }
    return address + "?immutable=1";
}

} // namespace

DatabaseAnswer askDatabase(const std::string& file, const std::string& question, const std::vector<std::string>& values,
    std::stop_token stop) {
    DatabaseAnswer answer;
    sqlite3* opened = nullptr;
    const int status =
        sqlite3_open_v2(addressOf(file).c_str(), &opened, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr);
    const std::unique_ptr<sqlite3, Close> database(opened);
    sqlite3_stmt* prepared = nullptr;
    if (status == SQLITE_OK)
        sqlite3_prepare_v2(opened, question.data(), static_cast<int>(question.size()), &prepared, nullptr);
    const std::unique_ptr<sqlite3_stmt, Close> statement(prepared);
    if (!prepared) {
        answer.error = opened ? sqlite3_errmsg(opened) : "it cannot be opened";
        return answer;
    }
    // Typing on gives up a long search.
    sqlite3_progress_handler(
        opened, 10000, [](void* token) -> int { return static_cast<std::stop_token*>(token)->stop_requested(); },
        &stop);
    for (size_t i = 0; i < values.size(); ++i)
        sqlite3_bind_text(
            prepared, static_cast<int>(i) + 1, values[i].data(), static_cast<int>(values[i].size()), SQLITE_STATIC);
    const int columns = sqlite3_column_count(prepared);
    for (int i = 0; i < columns; ++i)
        answer.columns.emplace_back(sqlite3_column_name(prepared, i));
    int step = SQLITE_DONE;
    while (answer.rows.size() < 10000 && (step = sqlite3_step(prepared)) == SQLITE_ROW) {
        std::vector<DatabaseValue>& row = answer.rows.emplace_back();
        for (int i = 0; i < columns; ++i) {
            switch (sqlite3_column_type(prepared, i)) {
            case SQLITE_NULL: row.emplace_back(); break;
            case SQLITE_INTEGER:
            case SQLITE_FLOAT: row.emplace_back(sqlite3_column_double(prepared, i)); break;
            default: {
                const auto bytes = static_cast<const char*>(sqlite3_column_blob(prepared, i));
                row.emplace_back(
                    std::string(bytes ? bytes : "", static_cast<size_t>(sqlite3_column_bytes(prepared, i))));
            }
            }
        }
    }
    if (step != SQLITE_DONE && step != SQLITE_ROW)
        answer.error = sqlite3_errmsg(opened);
    return answer;
}

} // namespace launcher
