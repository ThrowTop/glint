// Lua, the extensions, the folders and the session. Opens nothing. Each part is run by its name in a process and folder
// of its own, so the parts can run at the same time and one that hangs is known.

#include "app/pick.h"
#include "app/session.h"
#include "app/update.h"
#include "core/store.h"
#include "lua/config_file.h"
#include "lua/flow_import.h"
#include "lua/state.h"
#include "platform/windows_actions.h"
#include "platform/windows_apps.h"
#include "platform/windows_autostart.h"
#include "platform/windows_audio.h"
#include "platform/windows_clipboard.h"
#include "platform/windows_database.h"
#include "platform/windows_desktop.h"
#include "platform/windows_environment.h"
#include "platform/windows_files.h"
#include "platform/windows_names.h"
#include "platform/windows_preview.h"
#include "platform/windows_program.h"
#include "platform/windows_shortcut.h"

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#include <wrl/client.h>
#include <shlobj_core.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <format>
#include <iostream>
#include <map>
#include <mutex>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace launcher;
using namespace std::chrono_literals;

namespace {

int failures = 0;

void expect(bool condition, std::string_view what) {
    if (condition)
        return;
    std::println("FAIL: {}", what);
    ++failures;
}

double seconds(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// With a letter outside the system's code page. Set by main, for the part.
std::filesystem::path root;

void testConfig() {
    const auto file = root / "config" / "config.lua";
    replaceFile(root / "config" / "more.lua", "return 'pointer'");
    replaceFile(file, R"(
        glint.settings = { hotkey = "ctrl+k", results = 5, glass = "none", display = require("more") }
        glint.settings = {}
        glint.settings.background = "#10203040"
        glint.alias("vs", "Visual Studio")
        glint.alias("w", "https://example.org", "Example"))");
    Config config = loadConfig(file);
    expect(config.problems.empty(), config.problems.empty() ? "" : config.problems.front());
    expect(config.hotkey == "ctrl+k" && config.results == 5 && config.glass == GlassSetting::none &&
               config.display == DisplaySetting::pointer && config.background == "#10203040",
        "The settings are read, with require");
    expect(config.aliases == std::vector<Alias>{{"vs", "Visual Studio", ""}, {"w", "https://example.org", "Example"}},
        "The aliases are read");

    replaceFile(file, R"(glint.settings { hotkey = "k", results = 500, tint = "blue", color = "red", [1] = true }
        glint.alias("a", "b") error("stop"))");
    config = loadConfig(file);
    expect(config.problems.size() == 6, std::format("Six problems, got {}", config.problems.size()));
    expect(config.hotkey == "alt+space" && config.results == 8 && config.aliases.size() == 1,
        "Wrong settings keep their defaults and the rest counts");

    replaceFile(file, "glint.hotkey('Alt + V', 'c ') glint.hotkey('alt+x', { run = 'Lock' }) "
                      "glint.settings { width = 800, density = 'compact', highlight = '#4080ff', radius = 99 } "
                      "glint.key('Ctrl+L', 'actions') "
                      "glint.key('ctrl+g', { query = 'g ' }) glint.key('ctrl+b', 'fly')");
    config = loadConfig(file);
    expect(config.problems.size() == 2 && config.hotkeys == std::map<std::string, std::string>{{"alt+v", "query c "}, {"alt+x", "run Lock"}} &&
               config.width == 800 && config.density == DensitySetting::compact && config.radius == 14,
        "More shortcuts");
    expect(config.keys == std::map<std::string, std::string>{{"ctrl+l", "actions"}, {"ctrl+g", "query g "}},
        "Keys of the panel");

    replaceFile(file, "glint.key('F1', false) glint.key('shift + Up', { action = 'Copy Path' }) glint.key('a', 'down') ");
    config = loadConfig(file, {{"key:f1", "settings"}, {"key:tab", "down"}, {"hotkey:alt+x", ""}});
    expect(config.problems.size() == 1 && config.hotkeys == std::map<std::string, std::string>{{"alt+x", ""}} &&
               config.keys == std::map<std::string, std::string>{{"f1", ""}, {"tab", "down"}, {"shift+up", "action Copy Path"}} &&
               config.written == std::set<std::string>{"key:f1", "key:shift+up"},
        "A key can be off, and the file's count before the window's");

    replaceFile(file, "glint.settings {");
    expect(loadConfig(file).problems.size() == 1, "A file that is not Lua is one problem");

    replaceFile(file, newConfigFile());
    config = loadConfig(file);
    expect(config.problems.empty() && config.hotkey == "alt+space", "The new file is right");
    config = loadConfig(std::filesystem::path(LAUNCHER_EXTENSIONS) / "config.example.lua");
    expect(config.problems.empty(), config.problems.empty() ? "" : "The examples: " + config.problems.front());
    for (const auto& [name, value] : settingsOf({}))
        expect(config.written.contains(name), "The examples have every setting, also " + name);

    const auto editor = root / "config" / ".luarc.json";
    writeEditorFile(editor, "C:/one/glint.d.lua");
    writeEditorFile(editor, "C:/two/glint.d.lua");
    expect(readFile(editor)->contains("\"C:/two/glint.d.lua\"") && !readFile(editor)->contains("one"),
        "An editor's file follows the launcher");
    replaceFile(editor, "{}");
    writeEditorFile(editor, "C:/two/glint.d.lua");
    expect(readFile(editor) == "{}", "and stays when it was changed");

    const Choices choices{
        {"font", "Arial"}, {"results", "5"}, {"extension:emoji", "false"}, {"extension:web", "false"}, {"gone", "1"}};
    replaceFile(file, "glint.settings { results = 6 } glint.extension('web', true)");
    config = loadConfig(file, choices);
    expect(
        config.problems.empty() && config.font == "Arial" && config.results == 6, "The file counts before the window");
    expect(config.written == std::set<std::string>{"results", "extension:web"} &&
               config.extensions["emoji"] == "false" && config.extensions["web"] == "true",
        "also for extensions");
    expect(loadConfig(root / "config" / "none.lua", choices).results == 5, "There can be only choices");
    const auto chosen = root / "config" / "settings.lua";
    Choices odd = choices;
    odd["font"] = "A \"b\" \\c\n\t1";
    odd["a-b"] = "007";
    odd["preview"] = "true";
    odd["animations"] = "false";
    odd["alias:v \"s"] = "C:\\x";
    odd["key:f1"] = "";
    odd["key:ctrl+k"] = "page down";
    odd["key:ctrl+g"] = "query g ";
    odd["key:ctrl+d"] = "action Say \"x\"";
    odd["hotkey:alt+x"] = "run Lock";
    odd["hotkey:alt+y"] = "";
    expect(saveChoices(chosen, odd) && loadChoices(chosen) == odd, "Choices are kept");
    expect(loadConfig(chosen).results == 5 && loadConfig(chosen).preview == PreviewSetting::always && !loadConfig(chosen).animations && loadConfig(chosen).extensions["emoji"] == "false",
        "Their file can be config.lua too");
    bool whole = false;
    expect(saveChoices(chosen, {}) && loadChoices(chosen, &whole) == Choices() && whole, "There can be none");
    expect(readFile(chosen)->contains("\n    width = 680,\n") && !readFile(chosen)->contains("    --"), "Every setting is shown, none as a comment");
    replaceFile(chosen, "glint.settings = { width = 680, results = 5 }");
    expect(loadChoices(chosen, &whole) == Choices{{"results", "5"}} && !whole, "The usual value is no choice, and a file can lack some");
    expect(loadConfig(root / "config" / "none.lua", settingsOf({})).problems.empty() &&
               settingsOf(loadConfig(root / "config" / "none.lua", settingsOf(config))) == settingsOf(config),
        "Every setting has a text that is read again");
    replaceFile(chosen, "glint.settings {");
    expect(!loadChoices(chosen) && !loadChoices(chosen).error().empty() && loadChoices(root / "none.lua").error().empty(),
        "A mistake in it is told");
    expect(settingsOf({}).at("position") == "20" && loadConfig(root / "none.lua", {{"position", "35"}}).position == 35 &&
               loadConfig(root / "none.lua", {{"position", "80"}}).position == 20,
        "The panel's place can be chosen, not too far down");
    expect(loadConfig(root / "none.lua", {{"emojiFont", "C:/emoji.ttf"}}).problems.empty(), "A setting that is gone, chosen once, is no problem");
    replaceFile(root / "config" / "get.lua", R"(
        local json = require("json")
        glint.settings { preview = glint.settings.preview == "auto" and "always" or "key", width = glint.settings().width + 20 }
        assert(launcher == glint and glint.settings.width == 700 and glint.settings.gone == nil)
        local value, problem = json.decode('{"a": [1, nul]}')
        assert(value == nil and problem == "no JSON at character 11", problem)
        local list = json.decode('[1, null, "\\u00e9x\\n"]', json.null)
        assert(#list == 3 and list[2] == json.null and list[3] == "éx\n")
        assert(json.decode("null") == nil and json.encode { a = json.null } == '{"a":null}')
        assert(json.encode({ { 1.5, "a\"b\1" }, {} }, 2) == '[\n  [\n    1.5,\n    "a\\"b\\u0001"\n  ],\n  []\n]'))");
    config = loadConfig(root / "config" / "get.lua");
    expect(config.problems.empty() && config.preview == PreviewSetting::always && config.width == 700,
        config.problems.empty() ? "config.lua reads settings" : config.problems.front());
    expect(loadConfig(file, {{"alias:vs", "Visual Studio"}}).aliases == std::vector<Alias>{{"vs", "Visual Studio", ""}},
        "An alias can be a choice");
    replaceFile(root / "alias.lua", "glint.alias('VS', 'Code')");
    expect(loadConfig(root / "alias.lua", {{"alias:vs", "Visual Studio"}}).aliases == std::vector<Alias>{{"VS", "Code", ""}},
        "One of the file replaces a chosen one");

    const auto flow = root / "flow";
    expect(readFlow(flow).aliases.empty(), "Without Flow there is nothing");
    replaceFile(flow / "Settings.json", "\xEF\xBB\xBF"
                                        R"({"QueryBoxFont": "Arial", "CustomShortcuts": [
        {"Key": "ex", "Value": "url https://example.org"}, {"Key": "example", "Value": "url https://example.org"},
        {"Key": "vs", "Value": "visual studio"}, {"Key": "", "Value": "x"}, 5]})");
    replaceFile(flow / "MultipleTopMostRecord.json", R"({"records": {"cs": [
        {"Title": "Counter-Strike 2", "PluginID": "791FC278BA414111B8D1886DFE447410"}, {"Title": "Other", "PluginID": "1"}]}})");
    const FlowSettings taken = readFlow(flow);
    expect(taken.font == "Arial" &&
               taken.aliases == std::vector<Alias>{{"example", "https://example.org", ""}, {"vs", "visual studio", ""}},
        "Flow's shortcuts, without those for beginnings of words");
    expect(taken.pins == std::vector<std::pair<std::string, std::string>>{{"cs", "Counter-Strike 2"}},
        "Flow's programs on top");
}

// With variables given to it: Windows' own are not changed.
void testEnvironment() {
    const Environment real = windowsEnvironment();
    expect(real.contains(L"path") && real.contains(L"USERPROFILE"), "Windows' variables are read, whatever the case of a name");

    const auto modules = real.find(L"PSModulePath");
    expect(modules == real.end() || !modules->second.contains(L"%ProgramFiles%"), "with the names in them filled in, as Explorer does");
    Environment named = {{L"Base", L"C:\\b"}, {L"A", L"%MIDDLE%\\a;%base%;%GONE%;100%"}, {L"Middle", L"%Base%\\m"}, {L"Self", L"%Self%;x"},
        {L"Odd", L"5%%BASE%"}, {L"One", L"%Two%"}, {L"Two", L"%One%"}};
    expandVariables(named);
    expect(named[L"A"] == L"C:\\b\\m\\a;C:\\b;%GONE%;100%" && named[L"Self"] == L"%Self%;x" && named[L"Odd"] == L"5%C:\\b",
        "A name in a variable is filled in, also one within another, and what is not known stays");

    SetEnvironmentVariableW(L"GLINT_DATA", L"C:\\trial");
    SetEnvironmentVariableW(L"GLINT_T_GIVEN", L"given");
    SetEnvironmentVariableW(L"GLINT_T_PATH", L"C:\\old");
    SetEnvironmentVariableW(L"GLINT_T_GONE", L"here");
    Environment windows = {{L"Glint_T_Path", L"C:\\old"}, {L"GLINT_T_GONE", L"here"}, {L"GLINT_DATA", L"C:\\other"}};
    int reads = 0;
    EnvironmentWatch watch([&] { ++reads; return windows; });
    const HWND window = static_cast<HWND>(watch.window());
    expect(window && GetAncestor(window, GA_PARENT) == GetDesktopWindow() && !IsWindowVisible(window),
        "The window is a top-level one, which gets announcements, and hidden");
    const auto announce = [&](const wchar_t* what) {
        SendMessageW(window, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(what));
    };
    const auto receive = [&] {
        MSG message;
        while (PeekMessageW(&message, window, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
    };
    LuaState lua(root, [](std::string) {});
    const auto is = [&](const std::string& name, std::optional<std::string> value) {
        lua_getglobal(lua.get(), "os");
        lua_getfield(lua.get(), -1, "getenv");
        lua_pushstring(lua.get(), name.c_str());
        lua_call(lua.get(), 1, 1);
        const char* const text = lua_tostring(lua.get(), -1);
        const bool same = value ? text && *value == text : !text;
        lua_pop(lua.get(), 2);
        return same && environmentVariable(name) == value;
    };

    const std::wstring longPath(5000, L'\u0416');
    windows = {{L"GLINT_T_PATH", longPath}, {L"GLINT_T_NEW", L"new"}, {L"GLINT_T_EMPTY", L""}};
    announce(nullptr);
    announce(L"intl");
    receive();
    expect(reads == 1 && is("GLINT_T_PATH", "C:\\old"), "Another announcement changes nothing");

    // Another thread reads meanwhile, and always gets a whole value.
    std::atomic<bool> torn = false;
    std::jthread reader([&](std::stop_token stop) {
        while (!stop.stop_requested()) {
            const auto path = environmentVariable("GLINT_T_PATH");
            if (path != "C:\\old" && (!path || path->size() != 10000))
                torn = true;
        }
    });
    announce(L"Environment");
    announce(L"Environment");
    receive();
    reader = {};
    expect(!torn, "A reader on another thread gets a whole value");
    expect(reads == 2, "Announcements in a row are one refresh");
    expect(environmentVariable("GLINT_T_PATH").value_or("").size() == 10000, "A changed variable is changed, a long one too");
    expect(is("GLINT_T_NEW", "new") && is("GLINT_T_EMPTY", ""), "New ones are added, an empty one too");
    expect(is("GLINT_T_GONE", std::nullopt), "One that was removed goes");
    expect(is("GLINT_T_GIVEN", "given") && is("GLINT_DATA", "C:\\trial"), "What Glint was given stays");

    // What a started program finds.
    wchar_t self[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const auto started = [&](const char* name) {
        return runForOutput({.program = toUtf8Text(self), .arguments = {"variable", name}}, {}, {}).output;
    };
    expect(started("GLINT_T_NEW").starts_with("new") && started("GLINT_T_GONE").starts_with("(none)"), "A started program has them");

    // A program found on PATH, only since the change.
    std::filesystem::create_directories(root / "tools");
    std::filesystem::copy_file(self, root / "tools" / "glint-t-tool.exe");
    const auto found = [] { return SearchPathW(nullptr, L"glint-t-tool.exe", nullptr, 0, nullptr, nullptr) > 0; };
    expect(!found(), "A program outside PATH is not found");
    windows[L"PATH"] = real.at(L"PATH") + L";" + (root / "tools").wstring();
    announce(L"Environment");
    receive();
    expect(found() && runForOutput({.program = "glint-t-tool", .arguments = {"variable", "GLINT_T_NEW"}}, {}, {}).output.starts_with("new"),
        "but is once its folder is in PATH");

    const Environment last = windows;
    windows.clear();
    announce(L"Environment");
    receive();
    expect(is("GLINT_T_NEW", "new"), "Nothing goes when Windows' variables cannot be read");
    windows = last;
    windows.erase(L"GLINT_T_NEW");
    announce(L"Environment");
    receive();
    expect(is("GLINT_T_NEW", std::nullopt), "One that came by a change can go again");
}

void testTimeLimit() {
    // Loops that LuaJIT compiles, and one that catches the error.
    for (const std::string_view code : {"local x = 0 while true do x = x + 1 end", "for i = 1, 1e18 do end",
             "while true do pcall(function() while true do end end) end"}) {
        LuaState lua(root, [](std::string) {});
        luaL_loadbuffer(lua.get(), code.data(), code.size(), "endless");
        const auto start = std::chrono::steady_clock::now();
        const auto result = lua.call(0, 0, 100ms);
        expect(result.outcome == LuaState::Outcome::failed && seconds(start) < 1, std::format("Stopped: {}", code));
        luaL_loadstring(lua.get(), "answer = 42");
        expect(lua.call(0, 0, 1s).outcome == LuaState::Outcome::done, "The state works on");
    }
    LuaState lua(root, [](std::string) {});
    luaL_loadstring(lua.get(), "while true do end");
    const auto start = std::chrono::steady_clock::now();
    const auto result = lua.call(0, 0, 10s, [&] { return seconds(start) > 0.05; });
    expect(result.outcome == LuaState::Outcome::abandoned && seconds(start) < 1, "A call can be abandoned");
}

// The answers of a host, waited for.
class Host {
public:
    explicit Host(std::vector<std::filesystem::path> folders)
        : host_(std::move(folders), root / "storage", {},
              {.commands = [this](std::vector<ExtensionCommand> commands) { commands_ = std::move(commands); },
                  .rows =
                      [this](uint64_t query, size_t handler, std::vector<ExtensionRow> rows) {
                          const std::lock_guard lock(mutex_);
                          rows_[query][handler] = std::move(rows);
                          ++shows_;
                      },
                  .answered =
                      [this](uint64_t query) {
                          const std::lock_guard lock(mutex_);
                          finished_ = query;
                          wake_.notify_all();
                      },
                  .acted = [] {},
                  .activity =
                      [this](Activity activity) {
                          const std::lock_guard lock(mutex_);
                          activities_.push_back(std::move(activity));
                          wake_.notify_all();
                      },
                  .pill =
                      [this](size_t, std::optional<ExtensionRow> pill) {
                          const std::lock_guard lock(mutex_);
                          pills_.push_back(std::move(pill));
                          wake_.notify_all();
                      },
                  .report =
                      [this](std::string text) {
                          const std::lock_guard lock(mutex_);
                          reports_.push_back(std::move(text));
                      }}) {}

    std::vector<ExtensionRow> ask(std::string text, const ExtensionRow* page = nullptr) {
        start(std::move(text), page);
        std::unique_lock lock(mutex_);
        expect(wake_.wait_for(lock, 10s, [&] { return finished_ == number_; }), "The extensions answer");
        std::vector<ExtensionRow> all;
        for (auto& [handler, rows] : rows_[number_])
            all.append_range(rows);
        return all;
    }
    // Keeps the rows of the query before, as the panel does.
    void start(std::string text, const ExtensionRow* page = nullptr) {
        ExtensionHost::Query query{.number = number_ + 1, .text = std::move(text), .kept = {number_}};
        if (page) {
            query.extension = page->extension;
            query.function = page->actions.at(0).function;
            query.kept.push_back(page->query);
        }
        ++number_;
        host_.query(std::move(query));
    }
    void run(const ExtensionRow& row, size_t action = 0) { host_.run(row, action); }
    void choose(const ExtensionRow& row, size_t choice) { host_.choose(row, choice); }
    void stop(uint64_t activity) { host_.stop(activity); }
    void closes() { host_.happened("close"); }
    void panel(bool open) { open ? host_.opened() : host_.closed(); }
    // The next pill, or nothing in this time.
    std::optional<std::optional<ExtensionRow>> pill(std::chrono::milliseconds time = 10s) {
        std::unique_lock lock(mutex_);
        if (!wake_.wait_for(lock, time, [&] { return !pills_.empty(); }))
            return std::nullopt;
        const auto first = std::move(pills_.front());
        pills_.pop_front();
        return first;
    }
    // The next activity in this state.
    Activity wait(Activity::State state) {
        std::unique_lock lock(mutex_);
        Activity found;
        const bool came = wake_.wait_for(lock, 10s, [&] {
            const auto at = std::ranges::find(activities_, state, &Activity::state);
            if (at == activities_.end())
                return false;
            found = *at;
            activities_.erase(activities_.begin(), at + 1);
            return true;
        });
        expect(came, "The activity goes on");
        return found;
    }
    int shows() {
        const std::lock_guard lock(mutex_);
        return shows_;
    }
    const std::vector<ExtensionCommand>& commands() const { return commands_; } // after an answer
    std::vector<std::string> reports() {
        const std::lock_guard lock(mutex_);
        return std::exchange(reports_, {});
    }

private:
    std::mutex mutex_;
    std::condition_variable wake_;
    std::map<uint64_t, std::map<size_t, std::vector<ExtensionRow>>> rows_;
    std::vector<Activity> activities_;
    std::deque<std::optional<ExtensionRow>> pills_;
    std::vector<ExtensionCommand> commands_;
    int shows_ = 0;
    std::vector<std::string> reports_;
    uint64_t finished_ = 0, number_ = 0;
    ExtensionHost host_; // last, because its thread uses the rest
};

void testExtensions() {
    const auto folder = root / "extensions";
    replaceFile(folder / "echo" / "init.lua", R"(
        local words = require("lib.words")
        glint.query(function(query)
            return { { title = words.loud(query), subtitle = 7, icon = "icon.png",
                action = function() print("did " .. query) end,
                actions = { { title = "More", action = function() error("no more") end } } } }
        end)
        glint.command("Say", function(query) return { { title = "said " .. query } } end)
        glint.command("bad", function() error({}) end)
        glint.command("odd", function() return { 1, {}, { title = "good" }, setmetatable({}, { __index = error }) } end)
        glint.command("number", function() return 5 end)
        glint.command("slow", function() while true do end end))");
    replaceFile(folder / "echo" / "lib" / "words.lua", "return { loud = string.upper }");
    replaceFile(folder / "broken" / "init.lua", "this is not Lua");
    replaceFile(root / "replacing" / "broken" / "init.lua",
        "glint.command('fixed', function() return { { title = 'yes' } } end)");

    {
        Host host({folder});
        auto rows = host.ask("abc");
        expect(host.reports().size() == 1, "A broken extension is reported and the others work");
        expect(rows.size() == 1 && rows[0].title == "ABC" && rows[0].subtitle == "7" &&
                   rows[0].icon.ends_with("icon.png") && rows[0].actions.size() == 2 &&
                   rows[0].actions[1].title == "More",
            "An extension gives rows");

        const ExtensionRow old = rows.at(0);
        host.run(old);
        host.run(old, 1);
        rows = host.ask("say  hello there");
        auto reports = host.reports();
        expect(reports.size() == 2 && reports[0] == "echo: did abc" && reports[1].contains("no more"),
            "Actions run, and their errors are reported");
        expect(rows.size() == 1 && rows[0].title == "said hello there", "A command answers alone");
        expect(host.ask("saying").at(0).title == "SAYING", "A longer word is no command");
        expect(host.ask("").empty(), "Nothing is asked for nothing");

        host.ask("one");
        host.ask("two");
        host.run(old);
        host.ask("three");
        expect(host.reports().empty(), "Rows long gone do nothing");

        expect(host.ask("bad ").empty() && host.reports().size() == 1, "An odd error is reported");
        expect(host.ask("number ").empty() && host.reports().size() == 1, "A number is no list");
        rows = host.ask("odd ");
        expect(rows.size() == 1 && rows[0].title == "good", "Good rows among bad ones are kept");
        host.reports();

        const auto start = std::chrono::steady_clock::now();
        host.start("slow ");
        std::this_thread::sleep_for(30ms);
        expect(host.ask("next").size() == 1 && seconds(start) < 0.5, "Typing on gives up a slow answer");
        expect(host.reports().empty(), "and that is no error");
        host.start("slow ");
        std::this_thread::sleep_for(30ms);
    }
    Host host({folder, root / "replacing"});
    expect(host.ask("fixed ").size() == 1, "A later folder replaces an extension");
}

// What extensions show above the panel.
void testPills() {
    const std::filesystem::path folder = root / "extensions";
    replaceFile(folder / "count" / "init.lua", R"(
        local asked, pressed = 0, 0
        glint.pill(function(opening)
            glint.wait(0.01)
            asked = asked + 1
            if pressed == 2 then return end
            return { title = asked .. (opening and " opening" or ""), subtitle = tostring(pressed), expires = 5, action = function() end,
                actions = { { title = "More", symbol = "plus", action = function() pressed = pressed + 1 end } } }
        end, { every = 0.5 }))");
    const auto title = [](const std::optional<std::optional<ExtensionRow>>& pill) { return pill && *pill ? (*pill)->title + " " + (*pill)->subtitle : "none"; };
    {
        Host host({folder});
        host.ask("x");
        expect(!host.pill(700ms), "Closed, no pill is asked for");
        host.panel(true);
        const auto first = host.pill();
        expect(title(first) == "1 opening 0" && (*first)->expires == 5 && (*first)->actions.size() == 2 &&
                   (*first)->actions[0].symbol.empty() && (*first)->actions[1].symbol == "plus",
            "It is asked on opening");
        auto start = std::chrono::steady_clock::now();
        const auto second = host.pill();
        expect(title(second) == "2 0" && seconds(start) > 0.4, "and again after its time");
        start = std::chrono::steady_clock::now();
        host.run(**second, 1);
        const auto third = host.pill();
        expect(title(third) == "3 1" && seconds(start) < 0.4, "and at once after its button");
        host.ask("y");
        host.run(**third, 1);
        const auto gone = host.pill();
        expect(gone && !*gone, "Nothing takes it away");
        host.panel(false);
        while (host.pill(100ms)) {
        }
        expect(!host.pill(700ms), "Closed again, it rests");
        expect(host.reports().empty(), "No problems");
    }
    replaceFile(folder / "count" / "init.lua", "glint.pill(function() error('no') end, { every = 0.5 })");
    {
        Host host({folder});
        host.panel(true);
        expect(title(host.pill()) == "none" && !host.pill(700ms) && host.reports().size() == 1, "One that fails is not asked again");
    }
    // When a pause began, for the pill of what plays.
    std::filesystem::copy(std::filesystem::path(LAUNCHER_EXTENSIONS) / "media" / "pause.lua", folder / "count" / "pause.lua");
    replaceFile(folder / "count" / "init.lua", R"(
        local since = require("pause")()
        glint.command("pause", function()
            local rows = {}
            local function see(now, playing, position, told, title)
                rows[#rows + 1] = { title = tostring(since({ app = "a", title = title or "Song", playing = playing, position = position, told = told }, now)) }
            end
            see(100, true, 1)
            see(160, false, 10, 150)
            see(300, false, 10, 290)
            see(300, false, 20, 290)
            see(400, false, 20, nil, "Other")
            see(500, true, 21)
            see(501, false, 22, 3)
            return rows
        end))");
    Host host({folder});
    std::string all;
    for (const ExtensionRow& row : host.ask("pause "))
        all += row.title + " ";
    expect(all == "nil 150 150 290 400 nil 500 ", "Pauses begin when they were told, or seen: " + all);
    for (const std::string& report : host.reports())
        expect(false, report);
}

// What takes time: programs, waiting, activities. And pages, previews and saved data.
void testWaiting() {
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size())));
    std::string program = toUtf8Text(self);
    std::ranges::replace(program, '\\', '/');
    replaceFile(root / "extensions" / "work" / "init.lua", "local program = '" + program + "'" + R"(
        local about = { title = "Works", subtitle = "for a test", symbol = "gear" }
        glint.command("wait", about, function(query)
            glint.show { { title = "soon" } }
            glint.wait(0.02)
            return { { title = "late " .. query } }
        end)
        glint.command("needs", function(query)
            return glint.missing(query, "A Tool", "Some.Tool") or { { title = "there" } }
        end)
        glint.command("long", function() glint.wait(60) return { { title = "never" } } end)
        glint.command("page", function()
            return { { title = "a page", page = function(query) return { { title = "in " .. query } } end } }
        end)
        glint.command("row", function()
            return { { title = "a row", accessory = "7", progress = 0.5, color = "#ff0000", iconOf = "C:/x.exe",
                preview = { text = "code", code = true }, query = "other ", pinned = true,
                content = { text = "\n  many\n  lines", lines = 2 } },
                { title = "a picture", content = { image = "C:/x.png", width = 533, height = 113 } } }
        end)
        glint.command("run", function()
            local lines = {}
            local result = glint.execute { program = program, arguments = { "print", 'a "b" c\\' }, input = "typed",
                line = function(line) lines[#lines + 1] = line end }
            return { { title = result.code .. table.concat(lines, "|") },
                { title = glint.execute({ program = program, arguments = { "print", "x" } }).output } }
        end)
        glint.command("terminal", function()
            local lines = {}
            local result = glint.execute { program = program, arguments = { "progress", "x" }, terminal = true,
                line = function(line) lines[#lines + 1] = line:gsub("\27", "%%") end }
            return { { title = result.code .. table.concat(lines, "|") } }
        end)
        glint.command("missing", function()
            local result, problem = glint.execute { program = "C:/no/such.exe" }
            return { { title = tostring(result) .. " " .. type(problem) } }
        end)
        glint.command("written", function()
            local file = glint.folder .. "/\xC4\x91.txt"
            local before, problem = glint.readFile(file)
            glint.writeFile(file, "a\r\nb")
            return { { title = tostring(before) .. " " .. problem .. " " .. #glint.readFile(file) } }
        end)
        glint.command("saved", function(query)
            local before = glint.load()
            glint.save({ text = query, list = { 1, 2.5, true } })
            return { { title = before and before.text .. #before.list or "nothing" } }
        end)
        glint.command("setget", function()
            glint.settings.width = 900
            glint.settings = {}
            local worked, problem = pcall(function() glint.settings = { width = 90 } end)
            assert(not worked and problem:find("init.lua:%d+: width cannot be"), problem)
            assert(not pcall(function() glint.settings.gone = 1 end))
            return { { title = tostring(glint.settings.width) .. tostring(glint.settings.tint) .. type(glint.settings()) } }
        end)
        glint.command("json", function()
            local value = glint.decode('{"a":[1,{"b":"\\u00e9\\n"}],"c":null,"d":-1.5e2}')
            return { { title = value.a[2].b .. value.d }, { title = glint.encode { 1, "\"x\"" } },
                { title = tostring(glint.decode("{")) } }
        end)
        glint.command("helped", function()
            local old = os.time { year = 2020, month = 3, day = 7 }
            return { { title = table.concat({ glint.size(850), glint.size(1536), glint.size(2 ^ 30 * 128), glint.age(os.time() - 7200),
                glint.age(old) }, ", "), info = "more", file = "C:/a.txt", preview = false,
                actions = { { title = "Remove", confirm = "It is gone then", action = function() glint.copy = nil end },
                    { title = "Drop", action = function() end } } } }
        end)
        glint.command("act", function()
            return { { title = "activity", action = function()
                glint.activity { title = "Loading", text = "first", copy = "a link" }
                glint.wait(0.02)
                glint.activity { text = "second", progress = 0.5 }
                glint.wait(0.02)
            end }, { title = "endless", action = function()
                glint.activity { title = "Endless" }
                glint.wait(60)
            end }, { title = "fails", action = function()
                glint.activity { title = "Fails" }
                glint.wait(0.01)
                error("broken")
            end } }
        end))");
    Host host({root / "extensions"});
    auto rows = host.ask("wait x");
    expect(rows.size() == 1 && rows[0].title == "late x" && host.shows() == 2, "Rows can come first and be replaced");
    expect(host.commands().size() == 14 && std::ranges::contains(host.commands(), ExtensionCommand{.keyword = "wait",
                                                                                      .extension = "work",
                                                                                      .title = "Works",
                                                                                      .subtitle = "for a test",
                                                                                      .symbol = "gear"}),
        "Commands tell what they are");
    expect(host.ask("needs cmd").at(0).title == "there", "A program that is there is not missed");
    const auto needed = host.ask("needs no-such-program");
    expect(needed.size() == 1 && needed[0].title == "Install A Tool" && needed[0].actions.size() == 2 && needed[0].actions[0].keepsOpen,
        "One that is not can be installed");

    auto start = std::chrono::steady_clock::now();
    host.start("long ");
    std::this_thread::sleep_for(20ms);
    rows = host.ask("page ");
    expect(seconds(start) < 1 && rows.size() == 1 && rows[0].actions.at(0).page, "Typing on ends a wait");
    const ExtensionRow page = rows.at(0);
    host.ask("one", &page);
    rows = host.ask("two", &page);
    expect(rows.size() == 1 && rows[0].title == "in two", "A page answers its own queries");

    rows = host.ask("row ");
    expect(rows.size() == 2 && rows[0].pinned && rows[0].content == ExtensionContent{"many\nlines", 2} && rows[1].content.width == 533 &&
               rows[1].content.height == 113 && rows[1].content.image == "C:\\x.png" && !rows[1].pinned,
        "A row can show its content");
    expect(rows.size() == 2 && rows[0].accessory == "7" && rows[0].progress == 0.5 && rows[0].color == "#ff0000" &&
               rows[0].iconOf == "C:/x.exe" && rows[0].preview == ExtensionPreview{"", "code", true} &&
               rows[0].actions.at(0).query == "other ",
        "A row has all its parts");
    rows = host.ask("terminal ");
    expect(rows.size() == 1 && (rows[0].title == "7Begins|%50|Ends" || rows[0].title == "7%50|Begins|Ends"), "A program writes to a terminal: " + (rows.empty() ? "" : rows[0].title));
    rows = host.ask("run ");
    expect(rows.size() == 2 && rows[0].title == "7a \"b\" c\\|typed" && rows[1].title.starts_with("x"),
        std::format("A program gets its input and gives its lines: {}", rows.empty() ? "" : rows[0].title));
    rows = host.ask("missing ");
    expect(rows.size() == 1 && rows[0].title == "nil string", "A program that is not there is an answer too");
    expect(host.ask("written ").at(0).title == "nil missing 4", "A file with any name is written and read as it is");
    expect(host.ask("saved Ж").at(0).title == "nothing" && host.ask("saved y").at(0).title == "Ж3",
        "Saved data comes back");
    expect(host.ask("setget ").at(0).title == "900niltable", "A changed setting is read back");
    rows = host.ask("json ");
    expect(rows.size() == 3 && rows[0].title == "é\n-150" && rows[1].title == "[1,\"\\\"x\\\"\"]" &&
               rows[2].title == "nil",
        "JSON is read and written");

    rows = host.ask("helped ");
    expect(rows.size() == 1 && rows[0].title == "850 B, 1.5 KB, 128 GB, 2 h, 7 Mar 2020" && rows[0].info == "more" &&
               rows[0].opensPreview == false,
        rows.empty() ? "nothing" : rows[0].title);
    expect(rows.at(0).actions.size() == 2 && rows[0].actions[0].page && !rows[0].actions[1].page, "Only one action asks first");
    const ExtensionRow asking = rows[0];
    rows = host.ask("", &asking);
    expect(rows.size() == 1 && rows[0].title == "Remove" && rows[0].subtitle == "It is gone then" && rows[0].actions.size() == 1 &&
               !rows[0].actions[0].page,
        "and then does it");

    rows = host.ask("act ");
    host.run(rows.at(0));
    expect(host.wait(Activity::State::running).text == "first", "An activity begins");
    const Activity second = host.wait(Activity::State::running);
    expect(second.text == "second" && second.progress == 0.5 && second.title == "Loading" && second.copy == "a link", "goes on");
    expect(host.wait(Activity::State::done).id == second.id, "and ends");
    host.run(rows.at(1));
    start = std::chrono::steady_clock::now();
    host.stop(host.wait(Activity::State::running).id);
    expect(host.wait(Activity::State::failed).text == "Stopped" && seconds(start) < 1, "One can be stopped");
    for (const std::string& report : host.reports())
        expect(false, report);
    host.run(rows.at(2));
    expect(host.wait(Activity::State::failed).text.contains("broken"), "One can fail");
    host.run(rows.at(1));
    host.wait(Activity::State::running); // the end does not wait for it
}

struct Loop {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> functions;

    void post(std::function<void()> function) {
        const std::lock_guard lock(mutex);
        functions.push_back(std::move(function));
        wake.notify_one();
    }
    template <class Waiting> void runWhile(Waiting waiting) {
        while (waiting()) {
            std::unique_lock lock(mutex);
            if (!wake.wait_for(lock, 20s, [this] { return !functions.empty(); })) {
                expect(false, "Something is still to come");
                return;
            }
            const auto function = std::move(functions.front());
            functions.pop_front();
            lock.unlock();
            function();
        }
    }
};

void testSession() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    const std::vector<Item> items = {{"id:one", "Portal 2", "", "C:\\one.exe", ItemKind::application, true, "", {}},
        {"id:two", "Portal Revolution", "", "", ItemKind::application, false, "", {}}};
    saveIndex(folders.cache / "index.tsv", items);
    replaceFile(folders.extensions / "echo" / "init.lua",
        "glint.query(function(q) return { { title = 'echo ' .. q } } end)");
    replaceFile(folders.data / "history.tsv", "damaged");
    Loop loop;
    const Session::Callbacks callbacks = {
        .post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}};
    {
        Session session(folders, callbacks);
        expect(session.problems().size() == 1 && std::filesystem::exists(folders.data / "history.tsv.damaged"),
            "A damaged history is kept aside and said");
        expect(std::filesystem::exists(folders.data / "config.lua"), "A first start writes the configuration");

        session.setQuery("portal");
        expect(session.rows().size() == 2 && session.rows()[0].title == "Portal 2", "Items are there at once");
        const Row first = session.rows()[0];
        std::vector<ActionKind> kinds;
        for (const RowAction& action : first.actions)
            kinds.push_back(action.kind);
        expect(kinds == std::vector{ActionKind::open, ActionKind::openAsAdministrator, ActionKind::showInFolder,
                            ActionKind::copyPath, ActionKind::pin},
            "A program has its actions");
        expect(session.rows()[1].actions.size() == 2, "A game has fewer");
        loop.runWhile([&] { return session.waitingForExtensions(); });
        expect(session.rows().size() == 3 && session.rows()[2].title == "echo portal", "Extensions come below");

        expect(session.act(1, 1) && session.rows()[0].title == "Portal Revolution" && session.rows()[0].pinned,
            "A row can be kept on top");
        session.setQuery("6*7");
        expect(session.rows().size() == 1 && session.rows()[0].title == "42", "A sum is a row");
        expect(!session.act(5, 0), "A row that is not there does nothing");
    }
    replaceFile(folders.data / "config.lua", R"(glint.settings { results = 1 } glint.alias('pp', 'portal 2')
        local where = glint.userFolder("home") .. "x"
        glint.command("own", function(q) return { { title = "own " .. q } } end)
        glint.home(function() return { { title = "at home" } } end))");
    {
        Session session(folders, callbacks);
        expect(session.problems().empty(), "No problems the second time");
        session.setQuery("portal");
        expect(session.rows().size() == 1 && session.rows()[0].title == "Portal Revolution", "The pin was remembered");
        session.setQuery("pp");
        expect(session.rows()[0].title == "Portal 2", "The alias works");
        session.setQuery("own x");
        loop.runWhile([&] { return session.waitingForExtensions(); });
        expect(session.rows().size() == 1 && session.rows()[0].title == "own x", "config.lua can have commands");
        session.reset();
        expect(!session.waitingForExtensions(), "Closed, nobody is asked for the empty search");
        session.refresh();
        loop.runWhile([&] { return session.waitingForExtensions(); });
        expect(!session.rows().empty() && session.rows().back().title == "at home", "Opened, extensions show theirs");
        const auto start = std::chrono::steady_clock::now();
        while (seconds(start) < 0.3) {
        }
    } // The end does not wait for the loop, nor for all the icons.
    loop.runWhile([&] { return !loop.functions.empty(); });

    // refresh() has put this PC's own programs there.
    saveIndex(folders.cache / "index.tsv", items);
    // Another program has the pins open.
    const HANDLE held = CreateFileW(
        (folders.data / "pins.tsv").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    {
        Session session(folders, callbacks);
        expect(session.problems().size() == 1 && !std::filesystem::exists(folders.data / "pins.tsv.damaged"),
            "A file in use is said and is not damaged");
        CloseHandle(held);
        session.setQuery("portal 2");
        session.act(0, 4);
        expect(loadPins(folders.data / "pins.tsv")->records.size() == 1, "and nothing writes over it");
    }
    loop.runWhile([&] { return !loop.functions.empty(); });

    const Folders gone = {root / "cache", L"?:\\nowhere", root / "bundled"};
    Session session(gone, callbacks);
    expect(!session.problems().empty(), "A missing data folder is said");
    session.setQuery("portal");
    expect(!session.rows().empty(), "and the rest works");
}

// Choosing something does not wait for Windows; what came of it follows.
void testOpening() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    // One that is not there, so nothing opens.
    const std::string gone = toUtf8Text(root / "gone.exe");
    saveIndex(folders.cache / "index.tsv", {{gone, "Gone", "", gone, ItemKind::application, false, "", {}}});
    std::filesystem::create_directories(folders.extensions);
    Loop loop;
    std::string told;
    const auto history = [&] {
        const auto known = loadHistory(folders.data / "history.tsv");
        return known ? known->records.size() : 0;
    };
    Session session(folders, {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {},
                                 .opened = [&](bool worked) { told += std::format("{}{},", worked ? "yes" : "no", history()); }});
    loop.runWhile([&] { return session.loadsExtensions(); });
    const auto choose = [&](ActionKind kind) {
        session.setQuery("gone");
        const std::vector<RowAction>& actions = session.rows().at(0).actions;
        const auto action = std::ranges::find(actions, kind, &RowAction::kind);
        const bool begun = action != actions.end() && session.act(0, static_cast<size_t>(action - actions.begin()));
        session.close();
        return begun;
    };
    expect(choose(ActionKind::open) && told.empty(), "It is begun, and nobody waits");
    loop.runWhile([&] { return told.empty(); });
    expect(told == "no0,", "What does not open is told and not remembered: " + told);
    session.run("Gone", {}, [&](bool worked) { told += worked ? "ran," : "failed,"; });
    expect(told == "no0,", "The same by its name");
    loop.runWhile([&] { return told == "no0,"; });
    expect(told == "no0,failed,", "and who asked is told: " + told);
    told.clear();
    // What is opened is only written down from now on.
    SetEnvironmentVariableW(L"GLINT_DATA", folders.data.c_str());
    expect(choose(ActionKind::open) && !history(), "Not remembered before it is open");
    loop.runWhile([&] { return told.empty(); });
    expect(told == "yes1," && loadHistory(folders.data / "history.tsv")->records.at(0).query == U"gone", "and then for what was typed: " + told);
}

// Programs, commands and files together, with the extension that finds the files.
void testRanking() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    // What is opened is only written down.
    SetEnvironmentVariableW(L"GLINT_DATA", folders.data.c_str());
    saveIndex(folders.cache / "index.tsv", {{"id:brake", "HandBrake", "", "", ItemKind::application, false, "", {}},
                                               {"id:short", "Shorthand Notes", "", "", ItemKind::application, false, "", {}}});
    std::filesystem::create_directories(folders.extensions);
    std::filesystem::copy(std::filesystem::path(LAUNCHER_EXTENSIONS) / "files", folders.extensions / "files");
    replaceFile(folders.extensions / "gen" / "init.lua", R"(
        glint.command("gen", { title = "Generate", words = "random" }, function() end)
        glint.item { title = "Roll", words = "random", action = function() end }
        glint.query(function(query) return { { title = "Search " .. query } } end))");
    const std::string files = toUtf8Text(root / "files");
    for (const char* folder : {"a", "b", "c", "d", "e", "f"})
        replaceFile(root / "files" / folder / "handoff.md", "x");
    replaceFile(folders.data / "config.lua", std::format("glint.extension('files', {{ below = true, folders = {{ [[{}]] }} }})", files));
    Loop loop;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    const auto settle = [&] { loop.runWhile([&] { return session.waitingForExtensions(); }); };
    const auto titles = [&] {
        std::string all;
        for (const Row& row : session.rows())
            all += (all.empty() ? "" : ", ") + row.title;
        return all;
    };
    const auto ask = [&](const char* query) {
        session.setQuery(query);
        settle();
        return titles();
    };
    const auto place = [&](std::string_view path) {
        const auto found = std::ranges::find(session.rows(), path, [](const Row& row) { return row.item.path; });
        return static_cast<size_t>(found - session.rows().begin());
    };
    loop.runWhile([&] { return session.loadsExtensions(); });
    expect(session.problems().empty(), session.problems().empty() ? "" : session.problems().front());
    const std::string four = "handoff.md, handoff.md, handoff.md, handoff.md";

    expect(ask("hand") == "HandBrake, " + four + ", Shorthand Notes, Search hand",
        "A program that begins so, files, the middle of a word: " + titles());
    session.setQuery("hando");
    expect(session.held() && titles().starts_with("HandBrake, "), "What matches badly waits, and the rows before stay");
    settle();
    expect(!session.held() && titles() == four + ", HandBrake, Generate, Roll, Search hando", "Files are above typing mistakes: " + titles());

    session.setQuery("hando");
    session.showHeld();
    expect(titles() == "HandBrake, Generate, Roll", "A key shows at once what waits");
    settle();
    expect(titles() == "HandBrake, Generate, Roll, " + four + ", Search hando", "and then nothing comes above it: " + titles());
    session.setQuery("handbr");
    expect(!session.held() && titles() == "HandBrake", "A good match does not wait");
    expect(ask("randmo") == "Generate, Roll, Search randmo", "Without files the others come when all have answered");

    // One that is not among the first four, found with the extension's own word.
    ask("hando");
    std::string daily;
    for (const char* folder : {"a", "b", "c", "d", "e", "f"}) {
        const std::string path = std::format("{}\\{}\\handoff.md", files, folder);
        if (place(path) == session.rows().size())
            daily = path;
    }
    ask("f handoff");
    const size_t row = place(daily);
    const auto remembers = [&](size_t count) {
        loop.runWhile([&] {
            const auto known = loadHistory(folders.data / "history.tsv");
            return !known || known->records.size() != count;
        });
    };
    expect(!daily.empty() && row < session.rows().size() && session.act(row, 0), "It is opened");
    remembers(1);
    expect(ask("hando").starts_with(four) && place(daily) == 0, "and is the first file from then on");
    ask("hand");
    expect(session.rows()[0].title == "HandBrake" && place(daily) == 1, "but below a program that begins so");
    ask("f ");
    ask("f handoff");
    expect(place(daily) == 0, "Also with the word");
    ask("hando");
    const std::string other = session.rows()[1].item.path;
    session.act(1, 0);
    // What was typed when it was chosen counts, though the panel closes before Windows has opened it.
    session.close();
    remembers(2);
    ask("hando");
    expect(place(other) == 0 && place(daily) == 1, "What was chosen for this query counts more");
    expect(loadHistory(folders.data / "history.tsv")->records.size() == 2, "It is saved");
    std::filesystem::remove(std::u8string(other.begin(), other.end()));
    session.close();
    ask("hando");
    expect(place(daily) == 0 && place(other) == session.rows().size(), "One that is gone is not found: " + titles());
    // The actions run on another thread.
    const auto start = std::chrono::steady_clock::now();
    while (!readFile(folders.data / "opened.txt").value_or("").contains(other) && seconds(start) < 5)
        Sleep(10);
    expect(readFile(folders.data / "opened.txt").value_or("").contains(daily), "They were opened");
}

// Usually only "f" finds files: then the normal search neither reads their names nor waits.
void testWithoutFiles() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    saveIndex(folders.cache / "index.tsv", {{"id:brake", "HandBrake", "", "", ItemKind::application, false, "", {}}});
    std::filesystem::create_directories(folders.extensions);
    std::filesystem::copy(std::filesystem::path(LAUNCHER_EXTENSIONS) / "files", folders.extensions / "files");
    replaceFile(folders.extensions / "slow" / "init.lua",
        "glint.query(function(query) glint.wait(0.2) return { { title = 'Search ' .. query } } end)");
    replaceFile(root / "files" / "handoff.md", "x");
    replaceFile(folders.data / "config.lua",
        std::format("glint.extension('files', {{ folders = {{ [[{}]] }} }})", toUtf8Text(root / "files")));
    Loop loop;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    const auto settle = [&] { loop.runWhile([&] { return session.waitingForExtensions(); }); };
    loop.runWhile([&] { return session.loadsExtensions(); });
    expect(session.problems().empty(), session.problems().empty() ? "" : session.problems().front());
    session.setQuery("hando");
    expect(!session.held() && session.rows().size() == 1 && session.rows()[0].title == "HandBrake", "What matches badly is there at once");
    settle();
    expect(session.rows().size() == 2 && session.rows()[1].title == "Search hando", "The normal search has no files");
    session.setQuery("f hando");
    settle();
    expect(session.rows().size() == 1 && session.rows()[0].title == "handoff.md", "The word finds them");
}

// Which key does what: the owner's, the usual ones and those that extensions ask for.
void testKeys() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    saveIndex(
        folders.cache / "index.tsv", {{"id:one", "Portal 2", "", "C:\\one.exe", ItemKind::application, true, "", {}}});
    replaceFile(folders.extensions / "keys" / "init.lua", R"(
        glint.item { title = "Shout", key = "Ctrl+G", hotkey = "Alt+G", action = function() end }
        glint.item { title = "Greedy", key = "f1", hotkey = "alt+g", action = function() end }
        glint.command("say", { title = "Say", hotkey = "alt+shift+s" }, function() end)
        assert(not pcall(glint.item, { title = "Wrong", key = "g", action = function() end }))
        assert(not pcall(glint.item, { title = "Asks", key = "ctrl+x", confirm = true, action = function() end }))
        glint.command("keys", function()
            local all = {}
            for _, key in ipairs(glint.keys()) do all[key.shortcut] = key.title end
            return { { title = all["ctrl+g"] .. " " .. all.f1 } }
        end))");
    Loop loop;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    const auto settle = [&] { loop.runWhile([&] { return session.waitingForExtensions(); }); };
    const auto useIn = [](const std::vector<Session::Key>& keys, std::string_view shortcut) {
        std::string all;
        for (const Session::Key& key : keys)
            all += key.shortcut == shortcut ? "[" + key.use + "]" : "";
        return all;
    };
    loop.runWhile([&] { return !session.commandLoads(); });
    session.setQuery("keys ");
    settle();
    expect(session.problems().empty(), session.problems().empty() ? "" : session.problems().front());
    expect(session.rows().size() == 1 && session.rows()[0].title == "Shout Preview", "Extensions know all the keys");
    expect(session.usualUse("ctrl+g") == "run Shout" && session.usualUse("f1") == "preview" && session.usualUse("x").empty(),
        "An extension gets a key that is free");
    expect(useIn(session.globalKeys(), "alt+g") == "[run Shout]" && useIn(session.globalKeys(), "alt+shift+s") == "[query say ]",
        "and the first one that asks for a shortcut everywhere");
    expect(session.titleOf("query say ") == "Say" && session.titleOf("page up") == "Page Up" && session.titleOf("query g ") == "Type \"g \"",
        "All have a title");

    session.setQuery("portal");
    expect(session.actionWith(0, "ctrl+o") && session.actionWith(0, "ctrl+p"), "The usual keys of a row");
    session.choose("key:ctrl+d", "action Show in Folder");
    session.choose("key:ctrl+p", "down");
    session.choose("key:ctrl+g", "");
    session.choose("hotkey:alt+g", "");
    session.setQuery("portal");
    expect(session.actionWith(0, "ctrl+d") == session.actionNamed(0, "show in folder") && !session.actionWith(0, "ctrl+o") &&
               !session.actionWith(0, "ctrl+p"),
        "The owner's keys take the place of a row's");
    expect(session.actionNamed(0, "Keep on Top").has_value() && !session.actionNamed(0, "Fly"), "An action has a name");
    expect(useIn(session.panelKeys(), "ctrl+g").empty() && useIn(session.panelKeys(), "ctrl+p") == "[down]" &&
               useIn(session.panelKeys(), "ctrl+o").empty() && useIn(session.globalKeys(), "alt+g").empty(),
        "and of all others");
    session.choose("width", "900", false);
    expect(session.config().width == 900 && !loadChoices(folders.data / "settings.lua")->contains("width"), "A choice can wait");
    session.saveChosen();
    expect(loadChoices(folders.data / "settings.lua")->at("width") == "900", "to be saved");
    settle();
}

void testPages() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    saveIndex(
        folders.cache / "index.tsv", {{"id:one", "Portal 2", "", "C:\\one.exe", ItemKind::application, true, "", {}}});
    replaceFile(folders.extensions / "list" / "init.lua", R"(
        glint.command("list", { title = "List Things" }, function(query)
            local sub = { title = "deeper", page = function(q) return { { title = "deep " .. q, query = "list back" } } end }
            return { sub, { title = "thing " .. query, action = function() end, keepOpen = true, actions = { sub } } }
        end)
        local way = 1
        glint.command("ways", { title = "Ways" }, function()
            local function to(n) return function() way = n end end
            return { { title = "way " .. way }, { title = "more" },
                choices = { chosen = way, { title = "A", action = to(1) }, { title = "B", action = to(2) } } }
        end)
        local done = 0
        glint.command("pick", { title = "Pick" }, function(query)
            return { { title = "done " .. done, action = function() done = done + 1 end, actionTitle = "Use", again = true } }
        end)
        local helped = glint.choices({ "One", "Two", "Three" }, 2)
        glint.command("helped", { title = "Helped" }, function()
            return { { title = "helped " .. helped.chosen }, choices = helped }
        end)
        glint.command("file", { title = "Two" }, function() return { { title = "two", file = "C:\\two.txt" } } end)
        glint.filesActions(function(paths) return { { title = #paths .. " " .. paths[1], action = function() end } } end)
        local happened = ""
        for _, event in ipairs { "open", "close", "choose" } do
            glint.on(event, function(title) happened = happened .. event .. title .. " " end)
        end
        glint.command("events", { title = "Events" }, function() return { { title = happened } } end)
        glint.item { title = "Nothing Much", action = function() end }
        glint.fileActions(function(path, folder)
            assert(folder == false)
            return { { title = "Look at " .. path, action = function() end }, { title = "Copy Path", action = function() end } }
        end))");
    Loop loop;
    std::string settingsOf;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {},
            .settings = [&](std::string extension) { settingsOf = std::move(extension); }});
    const auto settle = [&] { loop.runWhile([&] { return session.waitingForExtensions(); }); };
    const auto titles = [&] {
        std::string all;
        for (const Row& row : session.rows())
            all += (all.empty() ? "" : ", ") + row.title;
        return all;
    };
    session.setQuery("ways ");
    settle();
    expect(session.offers() && session.offers()->choices.size() == 2 && session.offers()->chosen == 0, "A list can offer ways to show it");
    session.offer(1);
    expect(session.offers()->chosen == 1 && titles() == "way 1, more", "The chosen one is seen at once");
    loop.runWhile([&] { return session.rows()[0].title != "way 2"; });
    expect(session.offers()->chosen == 1, "and the rows follow");
    session.setQuery("helped ");
    settle();
    expect(session.offers() && session.offers()->choices.size() == 3 && titles() == "helped 2", "The usual way counts first");
    session.offer(2);
    loop.runWhile([&] { return titles() != "helped 3"; });
    session.setQuery("pick x");
    settle();
    const auto again = session.actionWith(0, "shift+enter");
    expect(again == 1 && session.rows()[0].actions[1].title == "Use and Stay Open" && !session.staysOpen(0, 0) && session.staysOpen(0, *again),
        "What can be done again has a key that keeps the panel open");
    expect(session.act(0, *again) && session.act(0, *again) && titles() == "done 0" && session.query() == "pick x", "The list stays as it is");
    session.setQuery("pick y");
    settle();
    expect(titles() == "done 2" && session.typed() == "y", "and it was done each time");
    session.setQuery("nothing yet");
    settle();
    expect(!session.offers(), "Others have none");
    session.setQuery("list");
    expect(session.rows().size() == 1 && session.rows()[0].title == "List Things", "A command is found");
    const auto itsSettings = session.actionNamed(0, "Extension Settings");
    expect(itsSettings && !session.staysOpen(0, *itsSettings) && session.act(0, *itsSettings), "It leads to its settings");
    loop.runWhile([&] { return settingsOf.empty(); });
    expect(settingsOf == "list", "those of its extension");
    expect(session.staysOpen(0, 0) && session.act(0, 0) && session.query() == "list ", "and puts its word there");
    settle();
    expect(titles() == "deeper, thing ", "Then it answers");
    session.setQuery("list x");
    expect(titles() == "deeper, thing ", "Its rows stay while it thinks");
    settle();
    expect(titles() == "deeper, thing x", "until there are others");

    expect(session.showActions(1) && session.depth() == 1 && titles() == "Open, deeper", "The actions are a page");
    session.setQuery("dee");
    expect(titles() == "deeper", "with a search of its own");
    expect(session.staysOpen(0, 0) && session.act(0, 0) && session.depth() == 2, "A page opens on it");
    settle();
    session.setQuery("water");
    settle();
    expect(titles() == "deep water", "and answers");
    expect(session.back() == 0 && titles() == "deeper" && session.back() == 1 && titles() == "deeper, thing x" &&
               session.query() == "list x" && !session.back(),
        "All the way back");
    session.act(0, 0);
    settle();
    session.choose("extension:other", "false");
    expect(!session.depth(), "Loading the extensions again leaves their pages");
    loop.runWhile([&] { return session.waitingForExtensions(); });
    expect(titles() == "deeper, thing x", "and asks them again");
    session.act(0, 0);
    settle();
    expect(session.depth() == 1 && session.act(0, 0) && !session.depth() && session.query() == "list back",
        "A row can lead to another query");
    session.reset();
    expect(session.query().empty() && !session.depth(), "It begins anew");

    session.setQuery("portal");
    expect(session.actionWith(0, "ctrl+p") == 4u && !session.actionWith(0, "ctrl+q"), "Shortcuts find their action");
    expect(!session.staysOpen(0, 0) && session.staysOpen(0, 4), "Opening closes the panel, keeping on top does not");

    session.showActions(0);
    settle();
    expect(titles() == "Open, Run as Administrator, Show in Folder, Copy Path, Keep on Top for \"portal\", Look at C:\\one.exe",
        "Extensions add to the actions of a file, and nothing twice");
    session.setQuery("look");
    settle();
    expect(titles() == "Look at C:\\one.exe" && !session.staysOpen(0, 0) && session.act(0, 0) && !session.depth(),
        "They are found and done like the others");
    session.reset();
    session.setQuery("file ");
    settle();
    expect(session.rows()[0].actions.size() == 3 && session.rows()[0].item.path == "C:\\two.txt" &&
               session.rows()[0].extension.preview.file == "C:\\two.txt",
        "A row that is a file knows what files can do");
    expect(!session.marking() && session.mark(0) && session.marking() && session.marked(session.rows()[0]), "It can be marked");
    session.setQuery("portal");
    settle();
    expect(session.mark(0) && session.marks().size() == 2, "together with others");
    session.showMarked(0);
    settle();
    expect(titles() == "2 C:\\two.txt" && !session.marking(), "and something done with all");
    session.close();
    expect(session.marks().empty(), "Then the marks are gone");

    session.refresh();
    session.setQuery("nothing much");
    session.act(0, 0);
    session.close();
    session.close();
    session.setQuery("events ");
    settle();
    expect(titles() == "open chooseNothing Much close ", "Extensions are told what happens, once");
    loop.runWhile([&] { return session.refreshing(); });
}

// Not the drives of this PC: only a folder of its own.
void testFiles() {
    for (int i = 0; i < 300; ++i)
        replaceFile(root / std::format("folder{}", i % 10) / std::format("file {}.txt", i), "x");
    FileSearch search;
    const std::vector<std::string> folders = {toUtf8Text(root)};
    expect(search.find("file 123", folders, 10, {}).size() == 1, "A file is found by name");
    std::atomic<bool> done = false;
    std::thread forgetting([&] {
        while (!done)
            search.forget();
    });
    std::vector<std::jthread> finding;
    for (int i = 0; i < 4; ++i)
        finding.emplace_back([&] {
            for (int j = 0; j < 20; ++j)
                search.find("file", folders, 10, {});
        });
    finding.clear();
    done = true;
    forgetting.join();
    expect(search.find("file 12", folders, 100, {}).size() == 13, "It also is after being told to forget");

    const auto kinds = [&](std::string_view text, FileKind kind) { return search.find(std::string(text), folders, 1000, {}, {}, kind); };
    // The folder searched has its whole path as its name: "file 1" is in C:\Users\RUNNER~1\...\files too.
    expect(kinds("folder", FileKind::folders).size() == 10 && kinds("folder", FileKind::files).empty() &&
               kinds("file", FileKind::files).size() == 300 && kinds("file 123.txt", FileKind::folders).empty(), "Only files or only folders are found");
    expect(kinds("", FileKind::folders).size() == 11, "All folders without a text, with the one that is searched");

    const auto large = root / "large";
    replaceFile(large / "one" / "deep" / "er" / "a", std::string(1000, 'x'));
    replaceFile(large / "one" / "b", std::string(200, 'x'));
    replaceFile(large / "two \u0416" / "c", std::string(30, 'x'));
    const std::vector<uint64_t> sizes = folderSizes(
        {toUtf8Text(large / "one"), toUtf8Text(large / "two \u0416"), toUtf8Text(large / "not there"), toUtf8Text(large)}, {});
    expect(sizes == std::vector<uint64_t>{1200, 30, 0, 1230}, "The size of a folder is that of all in it");
    std::stop_source stopped;
    stopped.request_stop();
    expect(folderSizes({toUtf8Text(large)}, stopped.get_token()).size() == 1, "Counting can be given up");
}

// The saved names, brought up to date, are the same as reading everything.
void testSavedNames() {
    namespace fs = std::filesystem;
    const fs::path top = root / "tree", saved = root / "cache" / "tree.names";
    for (int i = 0; i < 200; ++i)
        replaceFile(top / std::format("a{}", i % 5) / std::format("b{}", i % 20) / std::format("Ünï {}.txt", i), "x");
    const auto paths = [](const FileNames& names) {
        std::vector<std::string> all;
        for (uint32_t i = 0; i < names.entries.size(); ++i)
            all.push_back(std::format("{} {} {} {}", names.path(i), names.path(i, true), names.entries[i].size, names.entries[i].time));
        std::ranges::sort(all);
        return all;
    };
    const auto same = [&](const ReadNames& read) { return paths(*read.names) == paths(*readNames(top.wstring(), {}, {}).names); };

    ReadNames first = readNames(top.wstring(), saved, {});
    if (!first.names->journal) {
        std::println("This drive has no journal");
        return;
    }
    expect(first.save && first.folders == 26 && same(first), "Everything is read the first time");
    expect(saveNames(saved, *first.names), "and saved");
    const ReadNames again = readNames(top.wstring(), saved, {});
    expect(!again.save && again.folders == 0 && same(again), "Nothing is read when nothing changed");

    replaceFile(top / "a0" / "b0" / "new.txt", "123");
    replaceFile(top / "a0" / "b5" / "deep" / "er" / "new.txt", "123");
    replaceFile(top / "a1" / "b1" / "Ünï 1.txt", "longer");
    fs::remove(top / "a1" / "b1" / "Ünï 21.txt");
    fs::remove_all(top / "a1" / "b6");
    fs::rename(top / "a2", top / "renamed");
    fs::rename(top / "a3" / "b3", top / "a4" / "moved");
    fs::rename(top / "a3" / "b8", top / "renamed" / "b2" / "b8");
    SetFileAttributesW((top / "a4" / "b4").c_str(), FILE_ATTRIBUTE_HIDDEN);
    const ReadNames later = readNames(top.wstring(), saved, {});
    expect(same(later) && later.folders < 20, "Only what changed is read, and it is right");
    expect(saveNames(saved, *later.names) && same(readNames(top.wstring(), saved, {})), "also after saving it again");
    const auto deep = std::ranges::count_if(paths(*later.names), [](const auto& path) { return path.contains("er\\new.txt"); });
    expect(deep == 1, "New folders are read to the bottom");

    std::string content = *readFile(saved);
    for (const size_t size : {size_t(5), size_t(40), content.size() / 2}) {
        replaceFile(saved, content.substr(0, size));
        const ReadNames read = readNames(top.wstring(), saved, {});
        expect(read.save && same(read), "A damaged file is not used");
    }
    fs::rename(top, root / "another");
    replaceFile(saved, content);
    replaceFile(top / "one.txt", "x");
    expect(readNames(top.wstring(), saved, {}).names->entries.size() == 2, "Another folder of that name is read anew");

    if (GetEnvironmentVariableW(L"GLINT_MEASURE", nullptr, 0))
        for (const std::wstring& drive : fixedDrives())
            for (int i = 0; i < 3; ++i) {
                const fs::path file = root / "cache" / std::format("{}.names", drive[0] == L'C' ? "c" : "d");
                const auto cpu = [] {
                    FILETIME a, b, kernel, user;
                    GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &user);
                    return (kernel.dwLowDateTime + user.dwLowDateTime) / 10000;
                };
                const auto before = cpu();
                const auto start = std::chrono::steady_clock::now();
                const ReadNames read = readNames(drive, file, {});
                const double reading = seconds(start) * 1000;
                const auto used = cpu() - before;
                const auto middle = std::chrono::steady_clock::now();
                if (!i)
                    saveNames(file, *read.names);
                std::println("{} entries, {} folders read in {:.0f} ms ({} CPU), saved in {:.0f} ms, {} KB", read.names->entries.size(),
                    read.folders, reading, used, seconds(middle) * 1000, fs::file_size(file) / 1024);
            }
}

void testCommandLine() {
    expect(commandLine({"-d", "C:\\a b\\", "say \"x\"", ""}) == R"(-d "C:\a b\\" "say \"x\"" "")",
        "Arguments are quoted as programs take them apart");
}

void testDatabase() {
    std::filesystem::create_directories(root);
    const std::string file = toUtf8Text(root / "a #1.db");
    const DatabaseAnswer missing = askDatabase(file, "SELECT 1", {}, {});
    expect(!missing.error.empty() && !std::filesystem::exists(root / "a #1.db"), "A missing file is said and not made");
    // The smallest there is: an empty file is an empty database.
    replaceFile(root / "a #1.db", "");
    const DatabaseAnswer answer = askDatabase(file, "SELECT ?1 AS word, 1.5 AS number, NULL AS none", {"it's"}, {});
    expect(answer.error.empty() && answer.columns == std::vector<std::string>{"word", "number", "none"} &&
               answer.rows == std::vector<std::vector<DatabaseValue>>{{"it's", 1.5, std::monostate()}},
        "A database answers");
    expect(!askDatabase(file, "SELEC", {}, {}).error.empty(), "A wrong question is an error");
}

void testProcesses() {
    const uint32_t self = GetCurrentProcessId();
    bool found = false;
    for (const Process& process : runningProcesses())
        found = found || (process.id == self && process.name == "launcher-app-tests.exe" && process.known && process.memory > 0);
    expect(found, "This process is listed");
    // Only what is touched counts, not what is merely reserved for it as private.
    const auto mine = [&] {
        const std::vector<Process> all = runningProcesses();
        return std::ranges::find(all, self, &Process::id)->memory;
    };
    constexpr size_t size = 64 << 20;
    const uint64_t before = mine();
    void* const memory = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    const uint64_t untouched = mine();
    expect(memory && untouched < before + size / 2, "Memory that was never used does not count");
    std::memset(memory, 1, size);
    expect(mine() > untouched + size / 2, "but what is used does");
    VirtualFree(memory, 0, MEM_RELEASE);
    expect(!endProcess(self, "another.exe"), "A process with another name is not ended");
    // One thread that only works is one processor's share.
    std::atomic<bool> done = false;
    std::thread working([&] { while (!done) {} });
    const std::map<uint32_t, ProcessUse> uses = processUse(0.4, {});
    done = true;
    working.join();
    const double share = 1.0 / std::thread::hardware_concurrency();
    expect(uses.contains(self) && uses.at(self).processor > share * 0.3 && uses.at(self).processor < share * 1.7,
        "What a process uses of the processor is measured");
    expect(std::ranges::all_of(uses, [](const auto& each) {
        return each.second.processor >= 0 && each.second.processor <= 1 && each.second.graphics >= 0 && each.second.graphics <= 1;
    }), "as a share of the whole PC");
    expect(hasProgram("cmd") && !hasProgram("no-such-program"), "A program is found by its name");
}

// With a sound session of its own, so that nobody's volume changes. A PC without a sound device has nothing to test.
void testAudio() {
    using Microsoft::WRL::ComPtr;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    expect(!setAudio({"none"}, 0.5, std::nullopt), "What is not there cannot be set");
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX* format = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)) || FAILED(client->GetMixFormat(&format))) {
        std::println("No sound device");
        return;
    }
    expect(SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1'000'000, 0, format, nullptr)), "A session begins");
    CoTaskMemFree(format);
    const auto mine = [] {
        const std::vector<AudioSession> all = audioSessions();
        const auto found = std::ranges::find(all, GetCurrentProcessId(), &AudioSession::process);
        return found == all.end() ? AudioSession() : *found;
    };
    const AudioSession session = mine();
    expect(session.path.ends_with("launcher-app-tests.exe") && !session.device.empty() && !session.active && !session.system,
        "It is listed with its program and device");
    expect(setAudio({session.id}, 0.3, true), "It can be changed");
    expect(std::abs(mine().volume - 0.3) < 0.001 && mine().muted, "and is");
    expect(setAudio({session.id}, 1, std::nullopt) && mine().volume == 1 && mine().muted, "one without the other");
    setAudio({session.id}, std::nullopt, false);
    expect(!mine().muted, "and heard again");
}

void testApps() {
    const auto split = [](std::wstring_view command) {
        const SplitCommand parts = splitCommand(command);
        return parts.program + L"|" + parts.arguments;
    };
    const auto program = root / L"with space" / L"un install.exe";
    replaceFile(program, "");
    expect(split(program.wstring() + L" /S _?=C:\\a b") == program.wstring() + L"|/S _?=C:\\a b",
        "A path with spaces and no quotes is found");
    expect(split(program.wstring()) == program.wstring() + L"|", "also alone");
    expect(split(L"\"C:\\a b\\x.exe\" /quiet \"y z\"") == L"C:\\a b\\x.exe|/quiet \"y z\"", "Quotes are taken off");
    expect(split(L"MsiExec.exe /X{1}") == L"MsiExec.exe|/X{1}" && split(L"winget uninstall x") == L"winget|uninstall x" &&
               split(L"C:\\no such\\x.exe /S") == L"C:\\no such\\x.exe|/S" && split(L"") == L"|",
        "and names are enough");

    const auto start = std::chrono::steady_clock::now();
    const std::vector<InstalledApp> apps = installedApps();
    std::println("{} installed in {:.0f} ms", apps.size(), seconds(start) * 1000);
    std::set<std::string> ids;
    for (const InstalledApp& app : apps)
        ids.insert(app.id);
    expect(!apps.empty() && ids.size() == apps.size() && !ids.contains(""), "What is installed is listed, each once");
    expect(!uninstallApp("nothing") && !uninstallApp("user\\no such program") && !uninstallApp(""), "What is not there is not uninstalled");
    Host host({LAUNCHER_EXTENSIONS});
    expect(host.ask("apps ").size() == apps.size() && host.reports().empty(), "The extension shows them all");
    expect(host.ask("apps zzqxj").size() == 1, "or says that there is none");
}

// Without GitHub: what it answers, and what waits in the folder.
void testUpdate() {
    expect(versionOf("v1.10.2") == Version{1, 10, 2} && versionOf("1.2.3") < versionOf("1.10.0"), "Versions are compared by their numbers");
    for (const char* wrong : {"", "1.2", "1.2.3.4", "1.2.3-beta", "1..3", "-1.2.3", "v1.2.x", "..\\1.2.3"})
        expect(!versionOf(wrong), std::string("No version: ") + wrong);
    const std::string content = "an installer", hash = sha256Of(content);
    expect(sha256Of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 is right");
    const auto answer = [&](std::string_view address, std::string_view digest) {
        return readRelease(std::format(R"({{"tag_name":"v2.0.1","assets":[{{"name":"glint.pdb","size":5}},{{"name":"Glint-2.0.1-Setup.exe",
            "size":12,"digest":"{}","browser_download_url":"{}"}}]}})", digest, address));
    };
    const std::string good = "https://github.com/ThrowTop/glint/releases/download/v2.0.1/Glint-2.0.1-Setup.exe";
    const auto release = answer(good, "sha256:" + hash);
    expect(release && release->version == "2.0.1" && release->address == good && release->sha256 == hash && release->size == 12,
        "A release names its installer");
    expect(answer("https://example.com/Glint-2.0.1-Setup.exe", "sha256:" + hash)->address.empty() && answer(good, "")->address.empty(),
        "but not one from elsewhere, or one that cannot be checked");
    expect(!readRelease("<html>") && !readRelease("{}") && !readRelease(R"({"tag_name":"latest"})"), "Anything else is no release");

    const auto folder = root / L"update";
    expect(readUpdate(folder, "1.0.0").ready.empty() && !lastUpdateCheck(folder) && !installUpdate(folder), "There is nothing at first");
    replaceFile(folder / "Glint-2.0.1-Setup.exe", content);
    replaceFile(folder / "Glint-1.5.0-Setup.exe", "older");
    replaceFile(folder / "ready.txt", "2.0.1\n" + hash);
    expect(readUpdate(folder, "1.0.0").ready == "2.0.1" && !std::filesystem::exists(folder / "Glint-1.5.0-Setup.exe") &&
               std::filesystem::exists(folder / "Glint-2.0.1-Setup.exe"), "What is ready waits, and older ones go");
    UpdateState state = readUpdate(folder, "2.0.1");
    expect(state.updated && state.ready.empty() && !std::filesystem::exists(folder / "Glint-2.0.1-Setup.exe"), "After the update it is told");
    expect(!readUpdate(folder, "2.0.1").updated, "once");
    replaceFile(folder / "Glint-2.0.1-Setup.exe", "something else");
    replaceFile(folder / "ready.txt", "2.0.1\n" + hash);
    expect(!installUpdate(folder) && readUpdate(folder, "1.0.0").ready.empty(), "An installer that was changed is not started");

    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    saveIndex(folders.cache / "index.tsv", {{"id:one", "Portal", "", "C:\\one.exe", ItemKind::application, false, "", {}}});
    Loop loop;
    int updates = 0;
    Session session(folders, {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {},
                                 .update = [&] { ++updates; }});
    session.setUpdate("2.0.1");
    session.setQuery("portal");
    expect(session.rows().size() == 1, "What is typed is found without it");
    session.setQuery("");
    expect(!session.rows().empty() && session.rows().back().title == "Restart to Update" && session.act(session.rows().size() - 1, 0),
        "The empty search has a row for it");
    loop.runWhile([&] { return !updates; });
    expect(updates == 1, "which updates");
    expect(session.rows().back().actions.size() == 2 && session.rows().back().actions[1].title == "What's New" &&
               pageOf("2.0.1") == "https://github.com/ThrowTop/glint/releases/tag/v2.0.1", "and tells what is new");
}

// What starts with Windows is only read, and one value of our own is put there for a moment.
void testAutostart() {
    constexpr const wchar_t* run = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr const wchar_t* approved = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
    constexpr const wchar_t* name = L"glint test entry";
    struct Remove {
        ~Remove() {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, run, name);
            RegDeleteKeyValueW(HKEY_CURRENT_USER, approved, name);
        }
    } remove;
    const std::wstring command = L"\"%SystemRoot%\\no such program.exe\" --quiet";
    // 2020-01-01. Off from the start, so nothing would start it.
    const uint64_t ticks = (1577836800ull + 11644473600ull) * 10000000ull;
    BYTE state[12] = {3};
    memcpy(state + 4, &ticks, 8);
    RegSetKeyValueW(HKEY_CURRENT_USER, approved, name, REG_BINARY, state, sizeof(state));
    RegSetKeyValueW(HKEY_CURRENT_USER, run, name, REG_EXPAND_SZ, command.c_str(), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    const auto find = [&] {
        const auto start = std::chrono::steady_clock::now();
        const std::vector<StartupEntry> all = startupEntries();
        std::println("{} start with Windows, read in {:.0f} ms", all.size(), seconds(start) * 1000);
        const auto found = std::ranges::find(all, "glint test entry", &StartupEntry::name);
        return found == all.end() ? StartupEntry() : *found;
    };
    const StartupEntry entry = find();
    expect(entry.place == "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run" && entry.kind == StartupEntry::Kind::registry && !entry.everyone,
        "What starts with Windows says where that is written");
    expect(!entry.on && entry.since == 1577836800, "and that it is switched off, since when");
    expect(entry.missing && entry.program.ends_with("\\no such program.exe") && !entry.program.contains('%') && entry.command.contains('%'),
        "and that its program is gone");

    Host host({LAUNCHER_EXTENSIONS});
    auto rows = host.ask("startup glint test entry");
    expect(rows.size() == 2 && host.reports().empty() && rows[0].accessory == "Registry · Off" && rows[0].opensPreview == false &&
               std::ranges::contains(rows[0].preview.facts, std::pair<std::string, std::string>("Starts", "No, off since 2020-01-01")),
        "The extension shows it, and opens no preview by itself");
    expect(rows[0].actions.size() == 4 && rows[0].actions[1].title == "Start with Windows", "It can be switched on");
}

// The extension that comes with the launcher, against a copy of this program under a name of its own.
void testKill() {
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size())));
    std::filesystem::create_directories(root);
    const std::filesystem::path victim = root / "launcher-test-victim.exe";
    std::filesystem::copy_file(self, victim);
    std::wstring command = L"victim wait";
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(victim.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
            &startup, &process)) {
        expect(false, "The victim starts");
        return;
    }
    Host host({LAUNCHER_EXTENSIONS});
    auto rows = host.ask("kill launcher-test-VICTIM");
    expect(rows.size() == 1 && rows[0].title == "launcher-test-victim.exe" && rows[0].actions.size() == 1 &&
               rows[0].subtitle.contains("CPU 0.0 %") && rows[0].accessory.starts_with("RAM "),
        "The program is listed with what it uses");
    if (rows.size() == 1 && rows[0].choices.size() == 3) {
        expect(rows[0].chosen == 0 && rows[0].choices[1].title == "CPU", "It can be sorted by something else");
        host.choose(rows[0], 1);
        const auto sorted = host.ask("kill launcher-test-VICTIM");
        expect(sorted.size() == 1 && sorted[0].chosen == 1 && sorted[0].accessory.starts_with("CPU "), "which the rows then show");
        host.closes();
        rows = host.ask("kill launcher-test-VICTIM");
        expect(rows.size() == 1 && rows[0].chosen == 0, "until the panel closes");
    } else
        expect(false, "There are three ways to sort");
    expect(rows.size() == 1 && rows[0].opensPreview == false, "without a preview beside it");
    if (rows.size() == 1)
        host.run(rows[0]);
    expect(WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0, "and ended");
    // Windows can list it for a moment longer.
    bool listed = true;
    for (int i = 0; i < 40 && listed; ++i) {
        listed = !host.ask("kill launcher-test-victim").at(0).title.starts_with("Nothing runs");
        if (listed)
            std::this_thread::sleep_for(50ms);
    }
    expect(!listed, "and no longer listed");
    expect(host.reports().empty(), "without an error");
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

void testDataFolder() {
    const Folders now = {root / "cache", root / "old", root / "bundled"};
    replaceFile(now.data / "config.lua", "-- mine");
    replaceFile(now.data / "extensions" / "one" / "init.lua", "-- one");
    const auto location = [&] { return readFile(now.cache / "data-folder.txt").value_or(""); };

    expect(setDataFolder(now, "somewhere").has_value() && location().empty(), "Only a full path will do");
    const auto fresh = root / L"new \u0416";
    expect(!setDataFolder(now, fresh) && location() == toUtf8Text(fresh), "Another folder is remembered");
    expect(readFile(fresh / "config.lua") == "-- mine" &&
               readFile(fresh / "extensions" / "one" / "init.lua") == "-- one" &&
               readFile(now.data / "config.lua") == "-- mine",
        "The data is copied there and also stays");
    replaceFile(root / "synced" / "config.lua", "-- from another PC");
    expect(!setDataFolder(now, root / "synced") && readFile(root / "synced" / "config.lua") == "-- from another PC" &&
               !std::filesystem::exists(root / "synced" / "extensions"),
        "A folder with launcher data is used as it is");

    const auto zip = root / L"all \u0416.zip";
    expect(!exportData(now, zip) && readFile(zip).value_or("").starts_with("PK"), "Everything in one file");
    expect(exportData(now, now.data / "config.lua" / "all.zip").has_value(), "What cannot be written is told");

    Loop loop;
    Session session(now,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    replaceFile(root / "synced" / "extensions" / "two" / "init.lua", "-- two");
    session.choose("results", "5");
    session.useData(root / "synced");
    const auto extensions = session.extensions();
    expect(session.config().results == 8 && extensions.size() == 1 && extensions[0].name == "two" && extensions[0].own,
        "Another folder is used at once");
}

// The real apps of this PC, saved only in the test's folder.
void testWindows() {
    Loop loop;
    Session session({root / "cache", root / "data", root / "bundled"},
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    for (const std::string_view round : {"first", "again"}) {
        const auto start = std::chrono::steady_clock::now();
        session.refresh();
        loop.runWhile([&] { return session.refreshing(); });
        std::println("{} time: {} items and {} icons in {:.0f} ms", round, session.itemCount(),
            session.icons().icons.size(), seconds(start) * 1000);
    }
    session.choose("results", "5");
    const auto chosen = root / "data" / "settings.lua";
    const std::string written = readFile(chosen).value_or("");
    expect(written.contains("\n    results = 5,\n") && written.contains("\n    width = 680,\n"),
        "The choices are written as Lua, with all the other settings");
    replaceFile(chosen, "glint.settings { width = 900 }");
    session.refresh();
    loop.runWhile([&] { return session.refreshing(); });
    expect(session.config().width == 900 && session.config().results == 8, "What is written there by hand counts");
    replaceFile(chosen, "glint.settings {");
    session.refresh();
    loop.runWhile([&] { return session.refreshing(); });
    expect(session.config().width == 900 && !session.config().problems.empty(), "A mistake there changes nothing");
    session.choose("width", std::nullopt);
    size_t without = 0;
    for (const char letter : std::string_view("abcdefghijklmnopqrstuvwxyz")) {
        session.setQuery(std::string(1, letter));
        expect(!session.rows().empty() || letter == 'j' || letter == 'z', "Every common letter finds something");
        for (const Row& row : session.rows())
            without += session.icons().find(row.iconKey) == nullptr;
    }
    expect(without == 0, std::format("{} rows have no icon", without));
    const auto start = std::chrono::steady_clock::now();
    Session next({root / "cache", root / "data", root / "bundled"},
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    std::println("Ready from its files in {:.1f} ms", seconds(start) * 1000);
}

// The settings that extensions declare, their words, and copies of those that came with the launcher.
void testOptions() {
    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    const auto config = folders.data / "config.lua";
    replaceFile(folders.extensions / "one" / "init.lua", R"(-- one
        local model = glint.option("model", { title = "Model", choices = { { "a", "Aa" }, "b" }, default = "a" })
        local size = glint.option("size", { default = 3, min = 1, max = 9 })
        local on = glint.option("on", { default = false })
        local places = glint.option("end", { title = "Places", default = { "x", "y" } })
        local folder = glint.option("folder", { kind = "folder" })
        glint.option("clear", { title = "Clear", action = function()
            glint.activity { title = "cleared" }
            glint.execute { program = "waitfor", arguments = { "/t", "1", "glint-never" } }
        end })
        glint.command("one", { title = "One" }, function(query)
            return { { title = table.concat({ model, size, tostring(on), table.concat(places, "+"), tostring(folder), query }, " "),
                query = "one again" } }
        end))");
    replaceFile(folders.extensions / "one" / "more" / "data.txt", "data");
    replaceFile(folders.extensions / "two" / "init.lua", R"(-- two
        glint.command('two', function() end)
        glint.item { title = "Typed", action = function(typed) glint.activity { title = typed, details = "a\tb", open = true } end })");
    replaceFile(config, "");
    Loop loop;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    const auto settle = [&] { loop.runWhile([&] { return session.loadsExtensions() || session.waitingForExtensions(); }); };
    const auto answer = [&](std::string query) {
        settle();
        session.setQuery(std::move(query));
        settle();
        return session.rows().empty() ? std::string() : session.rows()[0].title;
    };
    const auto info = [&](std::string_view name) {
        for (const Session::ExtensionInfo& each : session.extensions()) {
            if (each.name == name)
                return each;
        }
        return Session::ExtensionInfo();
    };
    expect(answer("one q") == "a 3 false x+y nil q", "Settings begin with what the extension says: " + answer("one q"));
    using Kind = ExtensionOption::Kind;
    const auto options = info("one").options;
    std::vector<Kind> kinds;
    for (const ExtensionOption& option : options)
        kinds.push_back(option.kind);
    expect(kinds == std::vector{Kind::choice, Kind::number, Kind::toggle, Kind::list, Kind::folder, Kind::button},
        "and are known for the window");
    expect(options.size() == 6 && options[0].choices.size() == 2 && options[0].choices[0].second == "Aa" &&
               options[1].most == 9 && options[1].title == "size",
        "with what they can be");

    session.choose("option:one:model", jsonOf(OptionValue("b")));
    session.choose("option:one:size", "20");
    session.choose("option:one:on", "true");
    session.choose("option:one:end", jsonOf(std::vector<std::string>{"C:\\new \"x\"", "z"}));
    expect(answer("one q") == "b 9 true C:\\new \"x\"+z nil q", "They can be chosen: " + answer("one q"));
    const auto written = loadChoices(folders.data / "settings.lua");
    expect(written && *written == session.choices(), "and are read back as they were written");

    replaceFile(config, "glint.extension('one', { size = 5 }) glint.extension('one', { model = 'own' })");
    const Config merged = loadConfig(config, session.choices());
    expect(merged.problems.empty() && merged.written.contains("option:one:size") && !merged.written.contains("option:one:on") &&
               merged.extensions.at("one").contains("true") && merged.extensions.at("one").contains("own") &&
               merged.extensions.at("one").contains("5"),
        "config.lua counts first, one by one: " + merged.extensions.at("one"));
    replaceFile(config, readFile(folders.data / "settings.lua").value());
    expect(loadConfig(config).extensions == session.config().extensions, "Lines of settings.lua can be copied into it");
    replaceFile(config, "");

    session.nameKeyword("one", "one", "uno");
    expect(answer("uno q").ends_with(" q") && !answer("one q").ends_with(" q"), "A word can have another name");
    expect(info("one").keywords.size() == 1 && info("one").keywords[0].was == "one" && info("one").keywords[0].now == "uno",
        "which the window knows");
    answer("uno q");
    session.act(0, 0);
    expect(session.query() == "uno again" && session.renamed("one x") == "uno x" && session.renamed("two x") == "two x",
        "What the extension types follows it");
    session.nameKeyword("one", "one", "two");
    settle();
    expect(info("one").keywords[0].other == "two", "One that another has is told");
    session.nameKeyword("one", "one", "");
    expect(answer("one q").ends_with(" q") && !session.choices().contains("option:one:keywords"), "and it goes back");

    answer("one hello there");
    expect(session.typed() == "hello there" && (answer("no such"), session.typed() == "no such"), "What is typed is known without the word");
    std::string ran;
    session.run("no such", {}, [&](bool worked) { ran += worked ? "yes," : "no,"; });
    session.run("typed", "some words", [&](bool worked) { ran += worked ? "yes," : "no,"; });
    expect(ran == "no,yes,", "An item runs by its title: " + ran);
    loop.runWhile([&] { return session.activities().empty() || session.activities()[0].state == Activity::State::running; });
    const Activity said = session.activities().at(0);
    expect(said.title == "some words" && said.details == "a\tb" && said.opens && !said.seen, "and is told what was typed");
    session.close();
    expect(session.activities().size() == 1 && session.activities()[0].seen, "What has ended was seen once the panel closes");
    session.removeTask(said.id);
    expect(session.activities().empty(), "and can be taken away");

    session.press(info("one").options[5]);
    loop.runWhile([&] { return session.activities().empty(); });
    session.choose("option:one:on", std::nullopt);
    expect(session.startsLater() && session.activities().size() == 1, "What goes on is not ended by a setting");
    loop.runWhile([&] { return session.startsLater(); });
    settle();
    expect(session.activities().size() == 1 && session.activities()[0].state == Activity::State::done &&
               answer("one q").contains("false"),
        "which counts after it");

    expect(!info("one").own && info("one").bundled && !session.modify("one") && info("one").own && info("one").bundled &&
               readFile(folders.data / "extensions" / "one" / "more" / "data.txt") == "data",
        "One that came with the launcher can be copied whole");
    expect(session.modify("one").has_value(), "once");
    replaceFile(folders.data / "extensions" / "own" / "init.lua", "-- own");
    expect(info("own").own && !info("own").bundled && session.revert("own").has_value() && info("own").own,
        "One of the owner's has no original");
}

// Those that come with the launcher load without a complaint, and their settings have titles.
void testDefine() {
    const auto folder = root / "extensions";
    std::filesystem::create_directories(folder);
    std::filesystem::copy(std::filesystem::path(LAUNCHER_EXTENSIONS) / "define", folder / "define");
    Host host({folder});
    std::vector<ExtensionRow> rows;
    // "|run v|run n|running n|"
    const auto ask = [&](const std::string& query) {
        rows = host.ask("define " + query);
        std::string all = "|";
        for (const ExtensionRow& row : rows)
            all += row.title + " " + row.tag + "|";
        return all;
    };
    const auto starts = [&](const std::string& query, const std::string& with) {
        const std::string all = ask(query);
        expect(all.starts_with("|" + with + "|"), std::format("{} gives {} first, not {}", query, with, all.substr(0, 80)));
    };

    expect(ask("run").starts_with("|run v|run n|running n|running adj|"), "The word itself, once for each type, then what begins so");
    expect(rows.size() == 150 && !rows[0].subtitle.empty() && rows[0].preview.text.contains("Also: ") && rows[0].preview.text.contains("\n2.  "),
        "It has its meanings, examples and synonyms");
    expect(rows[0].actions.size() == 5 && rows[0].actions[0].title == "Copy Meaning" && rows[0].actions[2].shortcut == "tab" &&
               rows[0].actions[2].query == "define run",
        "Tab completes the word");
    expect(std::ranges::all_of(rows, [](const ExtensionRow& row) { return row.preview.open && !row.opensPreview; }), "The preview opens by itself, if the owner lets it");
    ExtensionRow page = rows[0];
    page.actions.erase(page.actions.begin(), page.actions.begin() + 3); // so the page comes first
    const auto meanings = host.ask("", &page);
    expect(meanings.size() > 20 && meanings[0].tag == "v" && meanings[0].preview.open && meanings[0].actions.size() == 1, "All meanings are a page");

    const std::string frequent = ask("beg");
    expect(frequent.find("|begin v|") < frequent.find("|beggar n|") && frequent.find("|beggar n|") < frequent.find("|begonia n|"),
        "Frequent words come first");
    expect(ask("ubiq").starts_with("|ubiquitous adj|ubiquity n|"), "The beginning of a word");
    const std::string middle = ask("phoni");
    expect(middle.contains("|symphonic adj|") && middle.find("|phonics n|") < middle.find("|symphonic adj|"), "The middle of a word comes after its beginning");

    starts("recieve", "receive v");
    starts("RECIEVE", "receive v");
    starts("definately", "definitely adv");
    starts("seperate", "separate adj");
    starts("occured", "occur v");
    expect(ask("reciev").contains("|receive v|"), "Also while the word is typed");

    starts("children", "child n");
    expect(!rows.empty() && rows[0].accessory == "children", "The form that was typed is said");
    starts("ran", "run v");
    starts("mice", "mouse n");
    starts("dogs", "dog n");
    starts("studies", "study n");
    starts("hoped", "hope v");
    starts("left", "left adj");
    expect(ask("left").contains("|leave v|") && ask("better").contains("|good adj|"), "A form that is a word too");
    starts("the", "the det");
    starts("with", "with prep");
    starts("don't", "don't v");
    starts("don\u2019t", "don't v");
    starts("i", "I pron");
    starts("caf\u00E9", "cafe n");
    starts("  ice   cream ", "ice cream n");

    for (const std::string& nothing : {std::string("zzzzqqqq"), std::string(500, 'a'), std::string("\u0436"), std::string("%d+[")})
        expect(ask(nothing) == "|No such word |" && rows[0].preview == ExtensionPreview(), "Nothing is found for " + nothing.substr(0, 10));
    expect(ask("") == "|", "Nothing is asked");
    host.closes();
    starts("run", "run v"); // read anew
    for (const std::string& problem : host.reports())
        expect(false, problem);
}

void testBundled() {
    const Folders folders = {root / "cache", root / "data", LAUNCHER_EXTENSIONS};
    Loop loop;
    Session session(folders,
        {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    loop.runWhile([&] { return session.loadsExtensions(); });
    for (const std::string& problem : session.problems())
        expect(false, problem);
    size_t options = 0;
    for (const Session::ExtensionInfo& extension : session.extensions()) {
        for (const ExtensionOption& option : extension.options) {
            ++options;
            expect(option.title != option.name, extension.name + "'s " + option.name + " has a title");
        }
        for (const Session::Keyword& keyword : extension.keywords)
            expect(keyword.other.empty(), std::format("{} calls {} and {}", keyword.now, extension.name, keyword.other));
    }
    expect(options > 25, std::format("There are {} settings", options));
}

void testStart() {
    const auto read = [](const wchar_t* line) { return readCommandLine(argumentsOf(line)); };
    const auto is = [&](const wchar_t* line, Task task, std::string_view text = "") {
        const CommandLine result = read(line);
        expect(result.task == task && result.text == text && result.problem.empty() == (task != Task::wrong), toUtf8Text(line));
    };
    is(L"glint.exe", Task::start);
    is(LR"("C:\a --query b\glint.exe")", Task::start);
    is(L"glint.exe --restarted 12", Task::start);
    is(LR"("C:\Program Files\Glint\glint.exe" --query "c ")", Task::open, "c ");
    is(L"glint.exe --query \"say \\\"hi\\\" \u0416\"", Task::open, "say \"hi\" \u0416");
    is(L"glint.exe --query \"one\ntwo\"", Task::open, "one two");
    is(L"glint.exe --query --toggle", Task::open, "--toggle");
    is(L"glint.exe --query \"\"", Task::start);
    is(L"glint.exe --toggle", Task::toggle);
    is(L"glint.exe --toggle --query \"c \"", Task::toggle, "c ");
    is(L"glint.exe --query \"c \" --toggle", Task::toggle, "c ");
    is(L"glint.exe --run \"Left Half\"", Task::run, "Left Half");
    is(L"glint.exe --help", Task::help);
    is(L"glint.exe --pick", Task::pick);
    is(L"glint.exe --pick --prompt Branch --json --index", Task::pick, "Branch");
    const CommandLine picks = read(L"glint.exe --index --pick");
    expect(picks.index && !picks.json, "What a list gives back");
    for (const wchar_t* const line : {L"glint.exe --json", L"glint.exe --prompt a", L"glint.exe --pick --toggle", L"glint.exe --pick --run a", L"glint.exe --pick --query a", L"glint.exe --pick --prompt"})
        is(line, Task::wrong);
    for (const wchar_t* const line : {L"glint.exe c", L"glint.exe --query", L"glint.exe --run", L"glint.exe --run \"\"", L"glint.exe --Toggle",
             L"glint.exe --run a --toggle", L"glint.exe --run a --query b", L"glint.exe --query a --query b"})
        is(line, Task::wrong);
    expect(read(L"glint.exe --background").background && !read(L"glint.exe").background, "In the background");

    expect(!toggleCloses(false, "", "", 0) && !toggleCloses(false, "c ", "c ", 0), "A closed panel opens");
    expect(toggleCloses(true, "", "", 0) && toggleCloses(true, "", "note", 1), "An open one closes, whatever is typed");
    expect(toggleCloses(true, "c ", "c ", 0), "or with the same query");
    expect(!toggleCloses(true, "c ", "c x", 0) && !toggleCloses(true, "c ", "", 0) && !toggleCloses(true, "c ", "c ", 1),
        "and gets the query when something else is there");
}

void testPick() {
    const auto lines = readPickLines("one\r\n\n  two \nthree\x01 four");
    expect(lines && lines->values == std::vector<std::string>{"one", "  two ", "three\x01 four"} && lines->places == std::vector<size_t>{0, 2, 3} &&
               lines->list.items[2].title == "three  four",
        "Each line is an item and comes back as it was");
    expect(readPickLines("")->values.empty() && readPickLines("\n \n")->values.empty(), "Nothing to choose from");
    const auto long_ = readPickLines(std::string(5000, 'x'));
    expect(long_->list.items[0].title.size() == PickLimits::text && long_->values[0].size() == 5000, "A long one is only shown shorter");
    std::string many;
    for (size_t i = 0; i <= PickLimits::items; ++i)
        many += "x\n";
    expect(!readPickLines(many) && readPickLines(std::string_view(many).substr(2)), "Not too many");

    const auto json = readPickJson(R"([ "plain", { "title": "Main", "subtitle": "of 2", "icon": "C:/a.png", "iconOf": "C:\\b.exe", "symbol": "folder",
        "color": "#ff0000", "accessory": "3 d", "value": "refs/main" }, { "title": 7, "value": 0.5, "selected": true, "icon": null } ])");
    expect(json && json->values == std::vector<std::string>{"plain", "refs/main", "0.5"} && json->list.selected == 2 &&
               json->list.items[1] == PickItem{"Main", "of 2", "C:\\a.png", "C:\\b.exe", "folder", "#ff0000", "3 d"} && json->list.items[2].title == "7",
        "Items of JSON have the names of rows");
    expect(readPickJson("[]")->values.empty() && readPickJson("{}")->values.empty(), "An empty list is read");
    for (const char* const wrong : {"", "{", "7", R"({"title":"a"})", R"([{"subtitle":"a"}])", "[null]", "[true]", R"([""])", R"(["a"] x)", R"([{"title":"a","value":{}}])",
             "return {}", "[[1]]"})
        expect(!readPickJson(wrong), std::string("Wrong: ") + wrong);

    PickList list = json->list;
    list.prompt = "Branch";
    const std::string data = packed(list);
    expect(unpacked(data) == list, "It comes over as it was");
    for (size_t size = 0; size < data.size(); ++size)
        expect(!unpacked(std::string_view(data).substr(0, size)), "Not a part of it");
    expect(!unpacked(data + "x") && !unpacked(packed({})) && !unpacked(std::string(64, '\xff')), "nor anything else");

    PickList numbers;
    for (int i = 0; i < 5000; ++i)
        numbers.items.push_back({.title = std::format("Item {}", 4999 - i), .subtitle = i == 4000 ? "special" : ""});
    numbers.selected = 4999;
    const Pick pick(numbers);
    expect(pick.plain && pick.find("").size() == PickLimits::rows && pick.find("").back() == 4999, "Many are cut around the selected one");
    expect(pick.find("4999").front() == 0 && pick.find("special") == std::vector<size_t>{4000}, "All of them are found, also by the second line");
    expect(Pick({.items = {{.title = "Fig b"}, {.title = "Fig a"}}}).find("fig") == std::vector<size_t>{0, 1}, "Those that match equally stay in order");

    const Folders folders = {root / "cache", root / "data", root / "bundled"};
    replaceFile(folders.extensions / "echo" / "init.lua", "glint.query(function(q) return { { title = 'echo ' .. q } } end)");
    Loop loop;
    Session session(folders, {.post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}});
    std::string told;
    const auto done = [&](std::optional<size_t> place) { told += place ? std::to_string(*place) + "," : "-,"; };
    PickList few{.prompt = "Fruit", .items = {{.title = "Apple", .icon = "https://a/b.png"}, {.title = "Pear", .icon = "\\\\pc\\b.png"}, {.title = "Peach", .icon = "C:\\b.png"}}, .selected = 1};
    const auto shared = std::make_shared<const Pick>(few);
    expect(session.pick(shared, done) == 1 && session.picking() && session.title() == "Fruit" && session.rows().size() == 3, "A list is shown before anything is loaded");
    expect(session.rows()[0].iconFile.empty() && session.rows()[1].iconFile.empty() && !session.rows()[2].iconFile.empty(), "Pictures only from a drive");
    loop.runWhile([&] { return session.loadsExtensions(); });
    session.setQuery("pea");
    session.refresh();
    loop.runWhile([&] { return session.refreshing(); });
    expect(session.rows().size() == 2 && session.rows()[0].title == "Pear", "Nothing else comes among it");
    expect(!session.staysOpen(1, 0) && session.act(1, 0) && told == "2," && !session.picking(), "The choice is told once: " + told);
    session.close();
    expect(told == "2," && session.title().empty() && session.rows().empty(), "and the search is back");
    expect(!std::filesystem::exists(folders.data / "history.tsv"), "Nothing of it is written");
    session.pick(shared, done);
    session.pick(shared, done);
    expect(told == "2,-," && session.picking(), "Another list takes the place of the first: " + told);
    session.reset();
    session.setQuery("6*7");
    expect(told == "2,-,-," && session.rows()[0].title == "42", "as the search does");
}

std::string stationName(HWINSTA station) {
    wchar_t name[256] = L"";
    DWORD bytes = 0;
    GetUserObjectInformationW(station, UOI_NAME, name, sizeof(name), &bytes);
    return toUtf8Text(name);
}

// Runs this part again in a window station of its own, because each has its own clipboard and that of the owner is not
// for tests: neither to read nor to write.
void runElsewhere() {
    const HWINSTA own = GetProcessWindowStation();
    const HWINSTA station = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS | GENERIC_READ | GENERIC_WRITE, nullptr);
    if (!station || !SetProcessWindowStation(station)) {
        expect(false, std::format("A window station can be made, error {}", GetLastError()));
        return;
    }
    const HDESK desktop = CreateDesktopW(L"glint-tests", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    SetProcessWindowStation(own);
    std::wstring place = std::filesystem::path(stationName(station)).wstring() + L"\\glint-tests";
    std::wstring line = std::wstring(GetCommandLineW());
    STARTUPINFOW start{.cb = sizeof(start), .lpDesktop = place.data(), .dwFlags = STARTF_USESTDHANDLES,
        .hStdInput = GetStdHandle(STD_INPUT_HANDLE), .hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE), .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
    PROCESS_INFORMATION process{};
    DWORD code = 1;
    if (desktop && CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) {
        WaitForSingleObject(process.hProcess, 15000);
        GetExitCodeProcess(process.hProcess, &code);
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    expect(code == 0, std::format("This part in {} ended with {}", stationName(station), code));
    CloseDesktop(desktop);
    CloseWindowStation(station);
}

// A program that asks and one that has the launcher's window: the answer comes back as an exit code.
void testHandover() {
    // Never the window of the launcher in use.
    if (stationName(GetProcessWindowStation()) == "WinSta0") {
        SetEnvironmentVariableW(L"GLINT_DATA", root.c_str());
        return runElsewhere();
    }
    std::vector<Shortcut::Request> asked;
    std::mutex mutex;
    const Shortcut shortcut([&](Shortcut::Request request) {
        if (request.task == Task::run && request.answer)
            request.answer(request.text == "Left Half" ? Answer::done : request.text == "None" ? Answer::unknown : Answer::failed, 0);
        const std::lock_guard lock(mutex);
        asked.push_back(std::move(request));
    });
    expect(runInLauncher("Left Half") == exitDone, "What was run is done");
    expect(runInLauncher("None") == exitError && runInLauncher("Broken") == exitError, "Others are errors");
    expect(asked.size() == 3 && asked[0].task == Task::run && asked[0].text == "Left Half", "and was asked for by its name");
}

struct Format {
    UINT id;
    std::string content;
};
Format unicodeText(std::wstring_view text) {
    std::wstring ended(text);
    return {CF_UNICODETEXT, std::string(reinterpret_cast<const char*>(ended.c_str()), (ended.size() + 1) * sizeof(wchar_t))};
}
Format named(const wchar_t* name, std::string content) { return {RegisterClipboardFormatW(name), std::move(content)}; }

// As another program copies.
void copyAs(const std::vector<Format>& formats) {
    const HWND window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    bool open = false;
    for (int i = 0; i < 100 && !(open = OpenClipboard(window)); ++i)
        Sleep(10);
    expect(open, "The test can copy");
    EmptyClipboard();
    for (const Format& format : formats) {
        const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, format.content.size());
        std::memcpy(GlobalLock(memory), format.content.data(), format.content.size());
        GlobalUnlock(memory);
        SetClipboardData(format.id, memory);
    }
    CloseClipboard();
    DestroyWindow(window);
}

// Rows of points as programs copy them.
Format bitmapOf(int width, int height, uint32_t color) {
    BITMAPINFOHEADER header{.biSize = sizeof(header), .biWidth = width, .biHeight = height, .biPlanes = 1, .biBitCount = 32};
    std::string content(reinterpret_cast<const char*>(&header), sizeof(header));
    for (int i = 0; i < width * height; ++i) {
        const uint32_t point = color + static_cast<uint32_t>(i % 200);
        content.append(reinterpret_cast<const char*>(&point), sizeof(point));
    }
    return {CF_DIB, content};
}

Format dropOf(const std::vector<std::string>& paths) {
    const DROPFILES header{.pFiles = sizeof(DROPFILES), .fWide = TRUE};
    std::string content(reinterpret_cast<const char*>(&header), sizeof(header));
    for (const std::string& path : paths) {
        const std::wstring wide = toWide(path);
        content.append(reinterpret_cast<const char*>(wide.c_str()), (wide.size() + 1) * sizeof(wchar_t));
    }
    return {CF_HDROP, content + std::string(sizeof(wchar_t), '\0')};
}

size_t filesIn(const std::filesystem::path& folder) {
    std::error_code error;
    size_t count = 0;
    for (const auto& file : std::filesystem::directory_iterator(folder, error))
        count += file.is_regular_file();
    return count;
}

// What is on the clipboard under this format, or nothing.
std::string onClipboard(UINT format) {
    std::string content;
    for (int i = 0; i < 100 && !OpenClipboard(nullptr); ++i)
        Sleep(10);
    if (const HANDLE data = GetClipboardData(format)) {
        content.assign(static_cast<const char*>(GlobalLock(data)), GlobalSize(data));
        GlobalUnlock(data);
    }
    CloseClipboard();
    return content;
}

// The window of a program that makes what it copied only when it is asked for.
class LateOwner {
public:
    struct Late {
        Format format;
        std::chrono::milliseconds takes{};
    };
    explicit LateOwner(std::vector<Late> all) : all_(std::move(all)), thread_([this] {
        WNDCLASSW type{.lpfnWndProc = window, .lpszClassName = L"glint.tests.late"};
        RegisterClassW(&type);
        const HWND own = CreateWindowExW(0, type.lpszClassName, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        SetWindowLongPtrW(own, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        OpenClipboard(own);
        EmptyClipboard();
        for (const Late& each : all_)
            SetClipboardData(each.format.id, nullptr);
        CloseClipboard();
        id_ = GetCurrentThreadId();
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
            DispatchMessageW(&message);
        DestroyWindow(own);
    }) {
        while (!id_)
            Sleep(1);
    }
    ~LateOwner() {
        PostThreadMessageW(id_, WM_QUIT, 0, 0);
        thread_.join();
    }
    std::atomic<int> made = 0;

private:
    static LRESULT CALLBACK window(HWND own, UINT message, WPARAM first, LPARAM second) {
        const auto self = reinterpret_cast<LateOwner*>(GetWindowLongPtrW(own, GWLP_USERDATA));
        if (message != WM_RENDERFORMAT || !self)
            return DefWindowProcW(own, message, first, second);
        for (const Late& each : self->all_) {
            if (each.format.id != first)
                continue;
            std::this_thread::sleep_for(each.takes);
            const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, each.format.content.size());
            std::memcpy(GlobalLock(memory), each.format.content.data(), each.format.content.size());
            GlobalUnlock(memory);
            SetClipboardData(each.format.id, memory);
            ++self->made;
        }
        return 0;
    }
    std::vector<Late> all_;
    std::atomic<DWORD> id_ = 0;
    std::thread thread_;
};

// What was copied comes back whole after Glint has used the clipboard.
void testLoan() {
    if (stationName(GetProcessWindowStation()) == "WinSta0")
        return runElsewhere();
    const auto formats = [] {
        std::vector<UINT> all;
        for (int i = 0; i < 100 && !OpenClipboard(nullptr); ++i)
            Sleep(10);
        for (UINT format = 0; (format = EnumClipboardFormats(format));)
            all.push_back(format);
        CloseClipboard();
        return all;
    };
    const auto text = [] {
        const std::string content = onClipboard(CF_UNICODETEXT);
        return content.empty() ? std::string("(none)") : toUtf8Text(reinterpret_cast<const wchar_t*>(content.c_str()));
    };
    const auto same = [](const Format& format) {
        // Windows can hand out some bytes more.
        return onClipboard(format.id).substr(0, format.content.size()) == format.content;
    };
    const auto has = [](const wchar_t* name) { return IsClipboardFormatAvailable(RegisterClipboardFormatW(name)) != 0; };
    const auto lend = [&](std::string_view what) {
        ClipboardLoan loan;
        expect(loan && loan.put("\u263A") && text() == "\u263A" && has(L"ExcludeClipboardContentFromMonitorProcessing") &&
                   has(L"CanIncludeInClipboardHistory"),
            std::format("{}: a text is there for a moment, out of the histories", what));
    };
    ClipboardHistory history(root / "clipboard");

    const DWORD move = 2;
    const std::vector<Format> rich{named(L"HTML Format", "Version:0.9 <b>bold</b>"), named(L"Rich Text Format", "{\\rtf1 bold}"),
        unicodeText(L"bold \u0416"), named(L"Glint Tests", std::string("\0\1\2", 3)), bitmapOf(30, 20, 0x102030),
        dropOf({"C:\\no such\\a.txt"}), named(L"Preferred DropEffect", std::string(reinterpret_cast<const char*>(&move), 4))};
    std::vector<Format> all = rich;
    all.push_back({CF_PRIVATEFIRST, "a handle"});
    copyAs(all);
    const std::vector<UINT> before = formats();
    lend("Many");
    expect(std::ranges::all_of(rich, same), "All forms are there again");
    std::vector<UINT> after = formats();
    after.resize(std::min(after.size(), rich.size()));
    expect(std::ranges::equal(after, rich, {}, {}, &Format::id), "in their order");
    expect(!IsClipboardFormatAvailable(CF_PRIVATEFIRST) && !has(L"Glint Loan"), "without what only their owner understands");
    expect(IsClipboardFormatAvailable(CF_BITMAP) && IsClipboardFormatAvailable(CF_TEXT), "and Windows makes the others of them");
    expect(!recordClipboard(history), "Coming back is not another copy");
    lend("Again");
    expect(std::ranges::all_of(rich, same), "and once more");

    const Format photo = bitmapOf(3840, 2160, 0x405060);
    copyAs({photo});
    auto start = std::chrono::steady_clock::now();
    {
        ClipboardLoan loan;
        std::println("Keeping 3840 x 2160 took {:.0f} ms", seconds(start) * 1000);
        expect(loan.put("x"), "In place of a picture");
        start = std::chrono::steady_clock::now();
    }
    std::println("Putting it back took {:.1f} ms", seconds(start) * 1000);
    expect(same(photo) && text() == "(none)", "A picture is there again, and nothing else");

    // Marks of a password store count by being there.
    for (const wchar_t* mark : {L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory", L"Clipboard Viewer Ignore"}) {
        copyAs({unicodeText(L"password"), named(mark, std::string(4, '\0'))});
        lend("Private");
        expect(text() == "password" && has(mark), "What is private stays so");
    }

    // Handles instead of memory.
    const HDC canvas = CreateEnhMetaFileW(nullptr, nullptr, nullptr, nullptr);
    Rectangle(canvas, 1, 2, 30, 40);
    const HENHMETAFILE drawing = CloseEnhMetaFile(canvas);
    const UINT size = GetEnhMetaFileBits(drawing, 0, nullptr);
    OpenClipboard(nullptr);
    EmptyClipboard();
    SetClipboardData(CF_ENHMETAFILE, drawing);
    SetClipboardData(CF_BITMAP, CreateBitmap(12, 8, 1, 32, nullptr));
    CloseClipboard();
    lend("Handles");
    OpenClipboard(nullptr);
    BITMAP points{};
    expect(GetEnhMetaFileBits(static_cast<HENHMETAFILE>(GetClipboardData(CF_ENHMETAFILE)), 0, nullptr) == size && size, "A drawing is there again");
    expect(GetObjectW(GetClipboardData(CF_BITMAP), sizeof(points), &points) && points.bmWidth == 12 && points.bmHeight == 8, "and a bitmap");
    CloseClipboard();

    // However it ends.
    copyAs(rich);
    DWORD number = GetClipboardSequenceNumber();
    {
        const ClipboardLoan loan;
    }
    expect(GetClipboardSequenceNumber() == number, "Unused, it changes nothing");
    std::stop_source stop;
    stop.request_stop();
    const std::string symbol = "x";
    expect(!pasteIntoFront(stop.get_token(), &symbol) && std::ranges::all_of(rich, same), "A paste that fails changes nothing");
    copyAs({});
    lend("Empty");
    expect(formats().empty(), "What was empty is so again");

    // Others.
    copyAs({unicodeText(L"old")});
    {
        ClipboardLoan loan;
        loan.put("x");
        copyAs({unicodeText(L"newer")});
    }
    expect(text() == "newer" && recordClipboard(history), "What somebody copied meanwhile stays, and is recorded");
    {
        ClipboardLoan loan;
        copyAs({unicodeText(L"newest")});
        loan.put("x");
    }
    expect(text() == "newest", "also just before");
    {
        ClipboardLoan loan;
        loan.put("x");
        for (const UINT format : {CF_TEXT, CF_OEMTEXT, CF_LOCALE})
            onClipboard(static_cast<UINT>(format));
    }
    expect(text() == "newest", "Reading is no copy");
    const auto hold = [](std::chrono::milliseconds time) {
        auto held = std::make_shared<std::atomic<bool>>(false);
        std::thread holder([time, held] {
            const HWND window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
            OpenClipboard(window);
            *held = true;
            std::this_thread::sleep_for(time);
            CloseClipboard();
            DestroyWindow(window);
        });
        while (!*held)
            Sleep(1);
        return holder;
    };
    std::thread holder = hold(900ms);
    {
        ClipboardLoan loan;
        expect(!loan && !loan.put("x"), "One that is in use is not lent");
    }
    holder.join();
    expect(text() == "newest", "and stays as it is");
    {
        ClipboardLoan loan;
        loan.put("x");
        holder = hold(900ms);
    }
    holder.join();
    expect(text() == "newest", "In use at the end, it is waited for");

    // What another program copies when it is asked to.
    copyAs(rich);
    {
        ClipboardLoan loan;
        expect(!loan.taken(), "Nothing is selected yet");
        copyAs({unicodeText(L"selected")});
        std::string read;
        expect(loan.taken() && loan.read([&] {
            read = toUtf8Text(static_cast<const wchar_t*>(GlobalLock(GetClipboardData(CF_UNICODETEXT))));
        }) && read == "selected", "The selection is read");
    }
    expect(std::ranges::all_of(rich, same), "and then what was there is back");

    // What is made only when it is asked for.
    {
        const Format other = named(L"Glint Tests", "other"), more = named(L"Glint Tests 2", "more"), last = named(L"Glint Tests 3", "last");
        const LateOwner owner({{other, 700ms}, {more, 700ms}, {last, 700ms}, {rich[2]}, {rich[0]}});
        start = std::chrono::steady_clock::now();
        lend("Late");
        expect(seconds(start) < 2, "Slow ones are waited for a second only");
        expect(same(rich[2]) && same(rich[0]) && same(other) && same(more) && !has(L"Glint Tests 3") && owner.made == 4,
            "What matters comes first, and what is late is left out");
    }
    {
        const BITMAPINFOHEADER header{.biSize = sizeof(header), .biWidth = 9000, .biHeight = 8000, .biPlanes = 1, .biBitCount = 32};
        Format large{CF_DIB, std::string(reinterpret_cast<const char*>(&header), sizeof(header))};
        large.content.resize(sizeof(header) + size_t(9000) * 8000 * 4);
        copyAs({large, named(L"Glint Tests", "other")});
        ClipboardLoan loan;
        expect(!loan && !loan.put("x"), "One that is too large is not given up for this");
    }
    expect(IsClipboardFormatAvailable(CF_DIB), "and is still there");

    // The object of a program that uses OLE, as Office, browsers and Explorer do.
    std::atomic<DWORD> id = 0;
    std::thread program([&] {
        OleInitialize(nullptr);
        Microsoft::WRL::ComPtr<IDataObject> object;
        SHCreateDataObject(nullptr, 0, nullptr, nullptr, IID_PPV_ARGS(&object));
        for (const Format& format : {rich[0], rich[2], named(L"Embed Source", "of a program")}) {
            FORMATETC kind{.cfFormat = static_cast<CLIPFORMAT>(format.id), .dwAspect = DVASPECT_CONTENT, .lindex = -1, .tymed = TYMED_HGLOBAL};
            STGMEDIUM medium{.tymed = TYMED_HGLOBAL};
            medium.hGlobal = GlobalAlloc(GMEM_MOVEABLE, format.content.size());
            std::memcpy(GlobalLock(medium.hGlobal), format.content.data(), format.content.size());
            GlobalUnlock(medium.hGlobal);
            object->SetData(&kind, &medium, TRUE);
        }
        expect(OleSetClipboard(object.Get()) == S_OK, "The test can copy an object");
        id = GetCurrentThreadId();
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
            DispatchMessageW(&message);
        object.Reset();
        OleUninitialize();
    });
    while (!id)
        Sleep(1);
    lend("Object");
    PostThreadMessageW(id, WM_QUIT, 0, 0);
    program.join();
    OleInitialize(nullptr);
    {
        Microsoft::WRL::ComPtr<IDataObject> object;
        FORMATETC kind{.cfFormat = static_cast<CLIPFORMAT>(rich[0].id), .dwAspect = DVASPECT_CONTENT, .lindex = -1, .tymed = TYMED_HGLOBAL};
        STGMEDIUM medium{};
        expect(OleGetClipboard(&object) == S_OK && object->GetData(&kind, &medium) == S_OK &&
                   std::string(static_cast<const char*>(GlobalLock(medium.hGlobal))).starts_with(rich[0].content),
            "Programs with OLE read it, also without the one that copied");
        ReleaseStgMedium(&medium);
        expect(text() == "bold \u0416" && !has(L"DataObject") && !has(L"Embed Source"), "and nothing leads to an object that is gone");
    }
    OleUninitialize();
}

void testClipboard() {
    if (stationName(GetProcessWindowStation()) == "WinSta0")
        return runElsewhere();
    const auto folder = root / "clipboard";
    const auto texts = [](ClipboardHistory& history, std::string_view wanted = "", size_t count = 300) {
        std::string all;
        const auto found = history.find(wanted, count);
        if (!found)
            return std::string("unreadable");
        for (const ClipboardHistory::Entry& entry : *found)
            all += (entry.picture.empty() ? entry.text.substr(0, 20) : "[" + entry.text + "]") + (entry.pinned ? "*|" : "|");
        return all;
    };

    // The store by itself.
    const std::string longer = "Long " + std::string(5000, 'x') + " \u00C9nd";
    {
        ClipboardHistory history(folder);
        expect(texts(history).empty() && !std::filesystem::exists(folder), "It begins empty and makes nothing");
        expect(history.add("first secret", ClipKind::text, 1) && history.add(longer, ClipKind::text, 2) && history.add("third", ClipKind::text, 3), "Texts are kept");
        expect(texts(history) == "third|" + longer.substr(0, 20) + "|first secret|", "the latest first: " + texts(history));
        expect(texts(history, "\u00E9ND") == longer.substr(0, 20) + "|" && texts(history, "SECRET") == "first secret|" &&
                   texts(history, "none").empty(),
            "Search finds the end of long ones, and small and large letters");
        expect(history.find("", 1)->size() == 1, "Only as many as wanted");
        expect(history.find(longer.substr(0, 50), 9)->at(0).text == longer, "A long one is whole");
        expect(history.pin(1, true) && !history.pin(9, true), "One is pinned");
        expect(history.find("", 1)->size() == 2, "Pinned ones are always shown");
    }
    for (const auto& file : std::filesystem::directory_iterator(folder)) {
        const std::string content = readFile(file.path()).value_or("");
        expect(!content.contains("secret") && !content.contains("xxxx"), "Nothing readable is on the disk");
    }
    expect(filesIn(folder) == 2, "The long one has a file");
    {
        ClipboardHistory history(folder);
        expect(texts(history).ends_with("first secret*|") && history.find("", 9)->size() == 3, "All is there after a restart");
        history.limit({.count = 1, .bytes = 1000000});
        history.add("fourth", ClipKind::text, 4);
        expect(texts(history) == "fourth|first secret*|" && filesIn(folder) == 1, "What is too much goes, with its file");
        history.forget();
        expect(history.remove(1) && texts(history) == "fourth|", "One is removed");
        history.add(longer, ClipKind::text, 5);
        expect(!history.add(std::string(1000001, 'y'), ClipKind::text, 6) && filesIn(folder) == 2, "One that is too large is not kept");
        expect(history.clear() && texts(history).empty() && filesIn(folder) == 1, "All are removed, with their files");
        history.add("kept", ClipKind::text, 7);
    }
    {
        const HANDLE held = CreateFileW(
            (folder / "index.bin").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        ClipboardHistory history(folder);
        expect(!history.find("", 9) && !history.add("lost", ClipKind::text, 8), "While its file is held nothing is written over it");
        CloseHandle(held);
        expect(texts(history) == "kept|", "and then it is there again");
    }
    replaceFile(folder / "index.bin", "damaged");
    {
        ClipboardHistory history(folder);
        expect(texts(history).empty() && history.add("new", ClipKind::text, 9) && std::filesystem::exists(root / "clipboard.damaged"),
            "A damaged one is kept aside");
        expect(history.clear() && !std::filesystem::exists(root / "clipboard.damaged"), "until all is cleared");
    }

    using Copied = ClipboardHistory::Copied;
    // What the clipboard says.
    ClipboardHistory history(folder);
    const auto records = [&](const std::vector<Format>& formats) {
        copyAs(formats);
        return recordClipboard(history);
    };
    const DWORD no = 0, yes = 1;
    const std::string off(reinterpret_cast<const char*>(&no), 4), on(reinterpret_cast<const char*>(&yes), 4);
    expect(!records({unicodeText(L"password"), named(L"ExcludeClipboardContentFromMonitorProcessing", "x")}), "Private: excluded");
    expect(!records({unicodeText(L"password"), named(L"CanIncludeInClipboardHistory", off)}), "Private: not for the history");
    expect(!records({unicodeText(L"password"), named(L"Clipboard Viewer Ignore", "x")}), "Private: ignored");
    expect(!records({unicodeText(L"password"), named(L"CanIncludeInClipboardHistory", "x")}), "Private: not to be understood");
    expect(!records({unicodeText(L"")}) && !records({}) && !records({{CF_HDROP, std::string(20, '\0')}}), "Nothing to keep");
    expect(texts(history).empty(), "None of it is there: " + texts(history));
    expect(records({unicodeText(L"plain \u0416"), named(L"CanIncludeInClipboardHistory", on)}) && texts(history) == "plain \u0416|",
        "A text is recorded");
    expect(records({unicodeText(L"cells"), bitmapOf(4, 4, 0)}) && texts(history, "cells") == "cells|", "A text comes before a picture");

    auto start = std::chrono::steady_clock::now();
    expect(records({bitmapOf(300, 200, 0x102030)}), "A picture is recorded");
    std::println("A small picture took {:.0f} ms", seconds(start) * 1000);
    expect(texts(history).starts_with("[300 \u00D7 200]|cells|"), "with its size: " + texts(history));
    const ClipboardHistory::Entry picture = history.find("picture", 9)->at(0);
    const std::filesystem::path file = std::u8string(picture.picture.begin(), picture.picture.end());
    const auto content = readProtected(file);
    expect(content && content->starts_with("\x89PNG") && !readFile(file)->contains("PNG"), "It is a PNG, encrypted");
    const FilePreview shown = previewFile(picture.picture, 150);
    expect(shown.picture && shown.picture->width == 150 && shown.picture->height == 100 && shown.picture->pixels[3] == 255, "It can be shown");
    expect(!readProtected(folder.parent_path() / "other.txt"), "Other files are not read as one");

    copyAs({unicodeText(L"between")});
    expect(history.copy(picture.id) == Copied::yes && recordClipboard(history) && history.find("picture", 9)->size() == 1 &&
               texts(history).starts_with("["),
        "Copied from the history it is the same one again");
    expect(records({bitmapOf(300, 200, 0x102030)}) && history.find("picture", 9)->size() == 1, "and so is the first copy");
    const uint64_t cells = history.find("cells", 9)->at(0).id;
    expect(history.copy(cells) == Copied::yes && recordClipboard(history) && texts(history).starts_with("cells|["), "The same for a text");

    // Files: only where they are.
    const std::filesystem::path place = root / "copied files";
    std::filesystem::create_directories(place / "Folder");
    replaceFile(place / "one.txt", "inside of it");
    replaceFile(place / L"zw\u00F6lf.txt", "2");
    const std::string one = toUtf8Text((place / "one.txt").wstring()), two = toUtf8Text((place / L"zw\u00F6lf.txt").wstring()),
                      directory = toUtf8Text((place / "Folder").wstring());
    const DWORD move = 2;
    const Format cut = named(L"Preferred DropEffect", std::string(reinterpret_cast<const char*>(&move), 4));
    expect(records({dropOf({one, two, directory}), cut, unicodeText(L"one.txt"), bitmapOf(4, 4, 0)}), "Files are recorded");
    const ClipboardHistory::Entry files = history.find("ZW\u00D6LF", 9)->at(0);
    expect(files.files == std::vector{one, two, directory} && files.picture.empty() && history.find("copied files", 9)->size() == 1,
        "before a text or picture, and found by name and place");
    expect(history.find("", 99, ClipKind::files)->size() == 1 && history.find("", 99, ClipKind::picture)->size() == history.find("picture", 99)->size(),
        "Only one kind is shown when it is asked for");
    for (const auto& file : std::filesystem::directory_iterator(folder))
        expect(!readFile(file.path())->contains("one.txt") && !readProtected(file.path()).value_or("").contains("inside of it"),
            "Not what is in them, nor their names to read");
    copyAs({unicodeText(L"between")});
    recordClipboard(history);
    std::string large = two;
    std::ranges::transform(large, large.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    expect(records({dropOf({directory, large, one})}) && history.find("copied files", 9)->size() == 1 && history.find("", 9)->at(0).id == files.id,
        "The same files in another order are the same");
    copyAs({unicodeText(L"between")});
    const std::string effect = (expect(history.copy(files.id) == Copied::yes, "They are copied"),
        onClipboard(RegisterClipboardFormatW(L"Preferred DropEffect")));
    expect(pathsOfDrop(onClipboard(CF_HDROP)) == one + "\n" + two + "\n" + directory && effect.size() >= 4 && effect[0] == 1,
        "all of them, to be copied and not moved: " + pathsOfDrop(onClipboard(CF_HDROP)));
    std::filesystem::remove(place / "one.txt");
    expect(history.copy(files.id) == Copied::yes && pathsOfDrop(onClipboard(CF_HDROP)) == two + "\n" + directory, "without one that is gone");
    expect(!recordClipboard(history) && history.find("copied files", 9)->at(0).files.size() == 3, "The entry stays whole");
    std::filesystem::remove_all(place);
    copyAs({unicodeText(L"between")});
    expect(history.copy(files.id) == Copied::missing && onClipboard(CF_UNICODETEXT).size() >= 16 && onClipboard(CF_HDROP).empty(),
        "When all are gone the clipboard stays as it is");
    expect(!records({dropOf({one}), named(L"Clipboard Viewer Ignore", "x")}), "Private files are not recorded");
    expect(pathsOfDrop("short").empty() && pathsOfDrop(dropOf({one}).content.substr(0, 40)).size() == 10, "A drop that ends early");
    expect(history.remove(files.id), "They can be removed");

    start = std::chrono::steady_clock::now();
    expect(records({bitmapOf(3840, 2160, 0x405060)}), "A large picture is recorded");
    std::println("3840 x 2160 took {:.0f} ms", seconds(start) * 1000);

    // Another program has it open.
    copyAs({unicodeText(L"locked")});
    const auto hold = [](std::chrono::milliseconds time, std::atomic<bool>& held) {
        return std::thread([time, &held] {
            // One without a window would not keep out another without one.
            const HWND window = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
            OpenClipboard(window);
            held = true;
            std::this_thread::sleep_for(time);
            CloseClipboard();
            DestroyWindow(window);
        });
    };
    for (const auto time : {100ms, 1500ms}) {
        std::atomic<bool> held = false;
        std::thread holder = hold(time, held);
        while (!held)
            Sleep(1);
        start = std::chrono::steady_clock::now();
        expect(recordClipboard(history) == (time == 100ms) && seconds(start) < 1.2, "It is tried again, but not for long");
        holder.join();
    }

    // Windows' notification, through the extension.
    const auto within = [](const auto& done) {
        for (int i = 0; i < 300 && !done(); ++i)
            Sleep(10);
        return done();
    };
    Folders folders = {root / "cache", root / "data", root / "bundled", root / "recorded"};
    std::filesystem::create_directories(folders.extensions);
    std::filesystem::copy(std::filesystem::path(LAUNCHER_EXTENSIONS) / "clipboard", folders.extensions / "clipboard");
    Loop loop;
    Session::Callbacks callbacks{
        .post = [&loop](std::function<void()> function) { loop.post(std::move(function)); }, .changed = [] {}, .listensToClipboard = true};
    {
        Session session(folders, callbacks);
        const auto settle = [&] { loop.runWhile([&] { return session.loadsExtensions() || session.waitingForExtensions(); }); };
        ClipboardHistory recorded(folders.clipboard);
        const auto has = [&](std::string_view text) {
            recorded.forget();
            return texts(recorded, text) == std::string(text) + "|";
        };
        settle();
        Sleep(100); // until it listens
        copyAs({unicodeText(L"heard")});
        expect(within([&] { return has("heard"); }), "What is copied is recorded");
        {
            const ClipboardAside aside;
            copyAs({unicodeText(L"own use")});
        }
        Sleep(200);
        expect(!has("own use"), "but not what Glint uses it for");
        copyAs({unicodeText(L"https://aui.test/x")});
        expect(within([&] { return has("https://aui.test/x"); }), "and it goes on");

        session.setQuery("c ");
        settle();
        expect(session.rows().size() == 2 && session.rows()[0].title == "https://aui.test/x" && session.rows()[1].title == "heard",
            "The extension shows it");
        const auto pin = session.actionNamed(1, "Pin");
        expect(pin && session.staysOpen(1, *pin) && session.act(1, *pin), "and pins it");
        loop.runWhile([&] { return session.rows().size() != 2 || !session.rows()[1].pinned; });
        copyAs({dropOf({"C:\\no such\\a.txt", "C:\\no such\\b.txt"})});
        expect(within([&] { return recorded.forget(), !recorded.find("no such", 9)->empty(); }), "Files too");
        session.setQuery("c b.txt");
        settle();
        expect(session.rows().size() == 1 && session.rows()[0].title == "a.txt, b.txt" && session.rows()[0].subtitle == "2 files \u00B7 C:\\no such" &&
                   session.rows()[0].extension.content.files.size() == 2,
            "The extension names them");
        session.setQuery("c hea");
        settle();
        expect(session.rows().size() == 1, "and searches");

        session.choose("option:clipboard:record", "false");
        settle();
        copyAs({unicodeText(L"unheard")});
        Sleep(300);
        expect(!has("unheard"), "Off, nothing is recorded");
        session.choose("option:clipboard:record", std::nullopt);
        settle();
        Sleep(100);
        copyAs({unicodeText(L"heard again")});
        expect(within([&] { return has("heard again"); }), "and on again it is");
        session.choose("extension:clipboard", "false");
        settle();
        copyAs({unicodeText(L"unheard")});
        Sleep(300);
        expect(!has("unheard"), "nor without the extension");
        for (const std::string& problem : session.problems())
            expect(false, problem);
        start = std::chrono::steady_clock::now();
    }
    expect(seconds(start) < 1, "It ends at once");
    folders.clipboard = root / "never";
    callbacks.listensToClipboard = false;
    Session session(folders, callbacks);
    session.choose("extension:clipboard", std::nullopt);
    loop.runWhile([&] { return session.loadsExtensions(); });
    copyAs({unicodeText(L"trial")});
    Sleep(200);
    expect(!std::filesystem::exists(folders.clipboard), "A trial records nothing");
}

} // namespace

int main(int count, char** arguments) {
    constexpr std::pair<std::string_view, void (*)()> parts[] = {{"config", testConfig}, {"environment", testEnvironment}, {"limit", testTimeLimit},
        {"extensions", testExtensions}, {"pills", testPills}, {"waiting", testWaiting}, {"session", testSession}, {"opening", testOpening}, {"ranking", testRanking}, {"nofiles", testWithoutFiles}, {"pages", testPages}, {"keys", testKeys},
        {"options", testOptions}, {"bundled", testBundled}, {"define", testDefine},
        {"files", testFiles}, {"names", testSavedNames}, {"command", testCommandLine}, {"database", testDatabase}, {"processes", testProcesses}, {"audio", testAudio}, {"apps", testApps}, {"autostart", testAutostart}, {"update", testUpdate},
        {"kill", testKill}, {"folder", testDataFolder}, {"windows", testWindows}, {"clipboard", testClipboard}, {"loan", testLoan}, {"start", testStart}, {"handover", testHandover}, {"pick", testPick}};
    const std::string_view name = count == 2 ? arguments[1] : "";
    // What the kill part starts and ends.
    if (name == "wait") {
        Sleep(20000);
        return 0;
    }
    // What the environment part starts.
    if (count == 3 && std::string_view(arguments[1]) == "variable") {
        std::println("{}", environmentVariable(arguments[2]).value_or("(none)"));
        return 0;
    }
    // What the waiting part starts: its argument, then its input, and a number of its own.
    if (count == 3 && std::string_view(arguments[1]) == "print") {
        std::string input;
        std::getline(std::cin, input);
        std::println("{}\n{}", arguments[2], input);
        return 7;
    }
    if (count == 3 && std::string_view(arguments[1]) == "progress") {
        DWORD mode = 0;
        const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!GetConsoleMode(out, &mode))
            return 1;
        SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        std::print("\x1b[31mBegins\x1b[m\n\x1b]9;4;1;50\x1b\\");
        std::fflush(stdout);
        std::println("Ends");
        return 7;
    }
    const auto part = std::ranges::find(parts, name, &std::pair<std::string_view, void (*)()>::first);
    if (part == std::end(parts)) {
        std::println(
            "Name a part: config, environment, limit, extensions, waiting, session, opening, ranking, nofiles, pages, processes, kill, folder, windows, clipboard, loan, start, handover, pick");
        return 2;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 1;
    root = std::filesystem::temp_directory_path() / L"launcher-tests-\u0416" / name;
    std::filesystem::remove_all(root);
    part->second();
    std::filesystem::remove_all(root);
    std::println("{}", failures ? std::format("{} failed", failures) : "All passed");
    return failures ? 1 : 0;
}
