#include "app/pick.h"

#include "lua/json.h"
#include "platform/windows_command.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <system_error>
#include <utility>

namespace launcher {
namespace {

// Nothing of it is run: the state only holds what the JSON says.
struct JsonReader {
    std::string_view text;
    PickInput input;
    std::string problem;

    // The field of the table on top. Nothing when it is not there, and not for something else than a text or a number.
    std::optional<std::string> field(lua_State* state, const char* name, size_t item) {
        lua_pushstring(state, name);
        lua_rawget(state, -2);
        std::optional<std::string> value;
        if (lua_isstring(state, -1)) {
            size_t size = 0;
            const char* const from = lua_tolstring(state, -1, &size);
            value = std::string(from, size);
        } else if (!lua_isnil(state, -1) && !lua_islightuserdata(state, -1) && problem.empty()) {
            problem = std::format("Item {}: \"{}\" has to be a text.", item + 1, name);
        }
        lua_pop(state, 1);
        return value;
    }

    void read(lua_State* state) {
        size_t failed = 0;
        lua_pushlightuserdata(state, this); // for null, so that a list has no holes
        if (!pushJson(state, text, lua_gettop(state), &failed)) {
            problem = std::format("The JSON is wrong at byte {}.", failed);
            return;
        }
        const size_t count = lua_istable(state, -1) ? lua_objlen(state, -1) : 0;
        if (!lua_istable(state, -1) || (!count && (lua_pushnil(state), lua_next(state, -2)))) {
            problem = "The JSON has to be a list.";
            return;
        }
        for (size_t i = 0; i < count && problem.empty(); ++i) {
            lua_rawgeti(state, -1, static_cast<int>(i + 1));
            if (lua_isstring(state, -1)) {
                size_t size = 0;
                const char* const from = lua_tolstring(state, -1, &size);
                std::string title(from, size);
                add({.title = title}, title, i);
            } else if (lua_istable(state, -1)) {
                const auto get = [&](const char* name) { return field(state, name, i).value_or(""); };
                PickItem item{.title = get("title"), .subtitle = get("subtitle"), .icon = fileOf(get("icon")), .iconOf = fileOf(get("iconOf")),
                    .symbol = get("symbol"), .color = get("color"), .accessory = get("accessory")};
                lua_pushstring(state, "selected");
                lua_rawget(state, -2);
                if (lua_isboolean(state, -1) && lua_toboolean(state, -1))
                    input.list.selected = i;
                lua_pop(state, 1);
                std::string value = field(state, "value", i).value_or(item.title);
                add(std::move(item), std::move(value), i);
            } else {
                add({}, "", i);
            }
            lua_pop(state, 1);
        }
    }

    void add(PickItem item, std::string value, size_t place) {
        if (!problem.empty())
            return;
        if (item.title.empty())
            problem = std::format("Item {} has no title.", place + 1);
        else if (auto wrong = addPick(input, std::move(item), std::move(value), place))
            problem = std::move(*wrong);
    }

    // As the program that asks means it: from its folder.
    static std::string fileOf(const std::string& name) {
        std::error_code error;
        return name.empty() ? "" : toUtf8(std::filesystem::absolute(toWide(name), error).make_preferred().wstring());
    }
};

std::expected<std::string, std::string> readInput() {
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (!in || in == INVALID_HANDLE_VALUE || GetFileType(in) == FILE_TYPE_UNKNOWN || GetConsoleMode(in, &mode))
        return std::unexpected("--pick reads its list from the standard input, such as: dir /b | glint.exe --pick");
    std::string text;
    while (true) {
        const size_t before = text.size();
        text.resize(before + 64 * 1024);
        DWORD read = 0;
        const bool more = ReadFile(in, text.data() + before, 64 * 1024, &read, nullptr) && read;
        text.resize(before + read);
        if (!more)
            break;
        if (text.size() > PickLimits::input)
            return std::unexpected(std::format("The list is longer than {} MB.", PickLimits::input / 1024 / 1024));
    }
    if (text.starts_with("\xEF\xBB\xBF"))
        text.erase(0, 3);
    if (text.contains('\0'))
        return std::unexpected("The list has to be text in UTF-8.");
    return text;
}

} // namespace

std::expected<PickInput, std::string> readPickJson(std::string_view text) {
    const std::unique_ptr<lua_State, void (*)(lua_State*)> state(luaL_newstate(), lua_close);
    JsonReader reader{text};
    // Without memory Lua leaves the function.
    if (!state || lua_cpcall(state.get(), [](lua_State* inside) {
            static_cast<JsonReader*>(lua_touserdata(inside, 1))->read(inside);
            return 0;
        }, &reader))
        return std::unexpected("The JSON could not be read.");
    if (!reader.problem.empty())
        return std::unexpected(std::move(reader.problem));
    return std::move(reader.input);
}

int pick(const CommandLine& line) {
    const auto fail = [](const std::string& problem) {
        say(problem + "\n", true);
        return exitError;
    };
    const auto text = readInput();
    if (!text)
        return fail(text.error());
    auto input = line.json ? readPickJson(*text) : readPickLines(*text);
    if (!input)
        return fail(input.error());
    PickList& list = input->list;
    if (list.items.empty())
        return fail("The list is empty.");
    list.prompt = line.text;
    // Bytes that are no UTF-8 are only shown as such; what comes back is what was given.
    for (PickItem& item : list.items) {
        for (const auto shown : {&PickItem::title, &PickItem::subtitle, &PickItem::symbol, &PickItem::accessory})
            item.*shown = toUtf8(toWide(item.*shown));
    }
    const std::string message = packed(list);
    if (message.size() > PickLimits::message)
        return fail("The list is too long.");

    const std::optional<Reply> reply = ask(Task::pick, message, outputIsRead);
    if (!reply)
        return fail("Glint does not answer.");
    if (reply->answer == Answer::cancelled)
        return exitCancelled;
    if (reply->answer != Answer::done || reply->number >= input->values.size())
        return fail("Glint could not show the list.");
    say((line.index ? std::to_string(input->places[reply->number]) : input->values[reply->number]) + "\n");
    return exitDone;
}

} // namespace launcher
