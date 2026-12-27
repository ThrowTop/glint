#include "platform/windows_command.h"

#include "platform/windows_startup.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <shellapi.h>

#include <chrono>
#include <format>
#include <optional>

namespace launcher {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// One for trying things out stands beside the one in use.
const bool trial = GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0) > 0;

HWND launcherWindow() { return FindWindowExW(HWND_MESSAGE, nullptr, Handover::className, nullptr); }

bool send(HWND launcher, HWND own, std::string_view request, UINT time) {
    COPYDATASTRUCT data{Handover::request, static_cast<DWORD>(request.size()), const_cast<char*>(request.data())};
    DWORD_PTR taken = 0;
    return SendMessageTimeoutW(launcher, WM_COPYDATA, reinterpret_cast<WPARAM>(own), reinterpret_cast<LPARAM>(&data),
               SMTO_ABORTIFHUNG, time, &taken) &&
           taken;
}

std::string requestOf(Task task, std::string_view text) { return static_cast<char>(task) + std::string(text); }

struct Reply {
    Answer answer;
    size_t number = 0;
};

// Gives the request to the running launcher, or to one that is started for it, and waits for its answer. Nothing when no
// launcher takes it; cancelled when it ends before it answers.
std::optional<Reply> ask(const std::string& request) {
    static std::optional<Reply> reply;
    reply.reset();
    const WNDCLASSEXW type{.cbSize = sizeof(WNDCLASSEXW),
        .lpfnWndProc = [](HWND window, UINT message, WPARAM first, LPARAM second) -> LRESULT {
            if (message == Handover::answerMessage) {
                reply = Reply{static_cast<Answer>(first), static_cast<size_t>(second)};
                return 0;
            }
            return DefWindowProcW(window, message, first, second);
        },
        .hInstance = GetModuleHandleW(nullptr),
        .lpszClassName = L"glint.asks"};
    RegisterClassExW(&type);
    const HWND own = CreateWindowExW(0, type.lpszClassName, nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr);
    // An elevated program can ask too; the launcher is not elevated.
    ChangeWindowMessageFilterEx(own, Handover::answerMessage, MSGFLT_ALLOW, nullptr);

    HANDLE process = nullptr;
    bool started = false;
    for (const auto end = Clock::now() + 15s; !process; Sleep(10)) {
        if (Clock::now() > end)
            return std::nullopt;
        const HWND launcher = launcherWindow();
        if (!launcher) {
            if (!started && !startLauncher(L"--background"))
                return std::nullopt;
            started = true;
            continue;
        }
        DWORD id = 0;
        GetWindowThreadProcessId(launcher, &id);
        process = OpenProcess(SYNCHRONIZE, FALSE, id);
        AllowSetForegroundWindow(id);
        // One that is just ending does not take it, and another one can follow.
        if (process && !send(launcher, own, request, 5000)) {
            CloseHandle(process);
            process = nullptr;
        }
    }
    while (!reply) {
        const DWORD waited = MsgWaitForMultipleObjects(1, &process, FALSE, INFINITE, QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&message);
        if (waited != WAIT_OBJECT_0 + 1 && !reply)
            reply = Reply{Answer::cancelled};
    }
    CloseHandle(process);
    return reply;
}

} // namespace

const wchar_t* const Handover::className = trial ? L"glint.trial.shortcut" : L"glint.shortcut";

std::vector<std::string> argumentsOf(const std::wstring& commandLine) {
    int count = 0;
    wchar_t** const given = CommandLineToArgvW(commandLine.c_str(), &count);
    std::vector<std::string> arguments;
    for (int i = 1; given && i < count; ++i)
        arguments.push_back(toUtf8(given[i]));
    LocalFree(given);
    return arguments;
}

bool isOnlyLauncher(const CommandLine& line) {
    // Held until the process ends.
    const HANDLE running = CreateMutexW(nullptr, FALSE, trial ? L"Local\\glint.trial.running" : L"Local\\glint.running");
    bool asked = false;
    // The other one can still be starting, or just be ending: then its window can still be there, but this one gets its
    // place soon after asking.
    for (int left = 40; left > 0; --left) {
        // Nearly always another one runs or none, and either is clear at once.
        const DWORD waited = WaitForSingleObject(running, left == 40 ? 0 : 50);
        if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED)
            return true;
        const HWND other = asked ? nullptr : launcherWindow();
        if (!other)
            continue;
        // Whoever started this one asks the other one itself.
        if (line.background)
            return false;
        DWORD process = 0;
        GetWindowThreadProcessId(other, &process);
        // The one that was just started may come to the front, and passes that on.
        AllowSetForegroundWindow(process);
        if (line.task != Task::start) {
            if (send(other, nullptr, requestOf(line.task, line.text), 1000))
                return false;
            continue;
        }
        asked = PostMessageW(other, Handover::showMessage, 0, 0);
        if (asked)
            left = 20;
    }
    return false;
}

int runInLauncher(const std::string& name) {
    const std::optional<Reply> reply = ask(requestOf(Task::run, name));
    if (reply && reply->answer == Answer::done)
        return exitDone;
    say(!reply                                 ? "Glint does not answer.\n"
            : reply->answer == Answer::unknown ? std::format("There is nothing called \"{}\" to run.\n", name)
            : reply->answer == Answer::failed  ? std::format("\"{}\" did not work.\n", name)
                                               : "Glint ended before it was done.\n",
        true);
    return exitError;
}

void say(std::string_view text, bool error) {
    HANDLE out = GetStdHandle(error ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (!out || GetFileType(out) == FILE_TYPE_UNKNOWN) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS))
            return;
        out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    }
    DWORD mode = 0, written = 0;
    if (GetConsoleMode(out, &mode)) {
        const std::wstring wide = toWide(text);
        WriteConsoleW(out, wide.data(), static_cast<DWORD>(wide.size()), &written, nullptr);
    } else {
        WriteFile(out, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    }
}

} // namespace launcher
