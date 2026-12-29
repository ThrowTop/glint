#include "platform/windows_program.h"

#include "core/log.h"
#include "core/shown_text.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace launcher {
namespace {

struct CloseIt {
    void operator()(void* handle) const {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, CloseIt>;

struct Pipe {
    Handle read, write;
    // The end that the program gets can be inherited, ours not.
    Pipe(bool programReads) {
        SECURITY_ATTRIBUTES inherited{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE from = nullptr, to = nullptr;
        CreatePipe(&from, &to, &inherited, 0);
        SetHandleInformation(programReads ? to : from, HANDLE_FLAG_INHERIT, 0);
        read.reset(from);
        write.reset(to);
    }
};

struct Terminal {
    HPCON console = nullptr;
    void close() {
        if (console)
            ClosePseudoConsole(std::exchange(console, nullptr));
    }
    ~Terminal() { close(); }
};

// As CommandLineToArgvW takes it apart.
void appendArgument(std::wstring& line, const std::wstring& argument) {
    if (!line.empty())
        line += L' ';
    if (!argument.empty() && argument.find_first_of(L" \t\n\"") == std::wstring::npos) {
        line += argument;
        return;
    }
    line += L'"';
    size_t slashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        line += c;
    }
    line.append(slashes * 2, L'\\');
    line += L'"';
}

void readAll(HANDLE pipe, const std::function<void(std::string_view)>& take) {
    char part[8192];
    DWORD count = 0;
    while (ReadFile(pipe, part, sizeof(part), &count, nullptr) && count)
        take({part, count});
}

} // namespace

std::string commandLine(const std::vector<std::string>& arguments) {
    std::wstring line;
    for (const std::string& argument : arguments)
        appendArgument(line, toWide(argument));
    return toUtf8(line);
}

ProgramResult runForOutput(
    const ProgramCall& call, std::stop_token stop, const std::function<void(std::string)>& line) {
    ProgramResult result;
    std::wstring command;
    // Quoted always: a path with a space would otherwise be tried part by part.
    command = L"\"" + toWide(call.program) + L"\"";
    for (const std::string& argument : call.arguments)
        appendArgument(command, toWide(argument));

    Pipe input(true), output(false), errors(false);
    STARTUPINFOEXW start{};
    start.StartupInfo = {.cb = sizeof(start),
        .dwFlags = STARTF_USESTDHANDLES,
        .hStdInput = input.read.get(),
        .hStdOutput = output.write.get(),
        .hStdError = errors.write.get()};
    Terminal terminal;
    if (call.terminal) {
        if (FAILED(CreatePseudoConsole({400, 50}, input.read.get(), output.write.get(), 0, &terminal.console))) {
            result.errors = "No terminal could be made";
            return result;
        }
        // Without these it would write to those of the launcher.
        start.StartupInfo.hStdInput = start.StartupInfo.hStdOutput = start.StartupInfo.hStdError = nullptr;
        errors.write.reset();
    }
    // Only these handles: another program started at the same time would otherwise keep the pipes open.
    HANDLE inherited[] = {input.read.get(), output.write.get(), errors.write.get()};
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    const std::unique_ptr<char[]> list(new char[size]);
    start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list.get());
    InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &size);
    if (call.terminal)
        UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, terminal.console,
            sizeof(terminal.console), nullptr, nullptr);
    else
        UpdateProcThreadAttribute(
            start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), nullptr, nullptr);

    wchar_t home[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    const std::wstring folder = call.folder.empty() ? home : toWide(call.folder);
    PROCESS_INFORMATION process{};
    const BOOL started = CreateProcessW(nullptr, command.data(), nullptr, nullptr, !call.terminal,
        (call.terminal ? 0 : CREATE_NO_WINDOW) | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
        folder.empty() ? nullptr : folder.c_str(), &start.StartupInfo, &process);
    DeleteProcThreadAttributeList(start.lpAttributeList);
    if (!started) {
        output.read.reset(); // the terminal ends only when nobody reads any more
        result.errors = GetLastError() == ERROR_FILE_NOT_FOUND ? call.program + " is not installed"
                                                               : call.program + " could not be started";
        log::write(log::Level::warning, "run", result.errors);
        return result;
    }
    const Handle running(process.hProcess), thread(process.hThread);
    // Ends with the launcher too.
    const Handle job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limit, sizeof(limit));
    AssignProcessToJobObject(job.get(), running.get());
    ResumeThread(thread.get());
    input.read.reset();
    output.write.reset();
    errors.write.reset();

    const std::stop_callback ending(stop, [&job] { TerminateJobObject(job.get(), 1); });
    std::thread writing([&] {
        DWORD written = 0;
        if (!call.input.empty())
            WriteFile(input.write.get(), call.input.data(), static_cast<DWORD>(call.input.size()), &written, nullptr);
        if (!call.terminal)
            input.write.reset();
    });
    std::thread complaining(
        [&] { readAll(errors.read.get(), [&](std::string_view part) { result.errors.append(part); }); });
    // The terminal goes on when the program has ended. Closing it gives what is still in it, to the reading below.
    std::thread closing;
    if (call.terminal)
        closing = std::thread([&] {
            WaitForSingleObject(running.get(), INFINITE);
            terminal.close();
        });
    std::string unfinished;
    TerminalText plain;
    readAll(output.read.get(), [&](std::string_view given) {
        const std::string text = call.terminal ? plain.take(given) : std::string();
        const std::string_view part = call.terminal ? std::string_view(text) : given;
        if (!line) {
            result.output.append(part);
            return;
        }
        unfinished.append(part);
        size_t begin = 0;
        for (size_t end = 0; (end = unfinished.find_first_of("\r\n", begin)) != std::string::npos; begin = end + 1) {
            if (end > begin)
                line(unfinished.substr(begin, end - begin));
        }
        unfinished.erase(0, begin);
    });
    if (line && !unfinished.empty())
        line(std::move(unfinished));
    writing.join();
    complaining.join();
    if (closing.joinable())
        closing.join();
    WaitForSingleObject(running.get(), INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(running.get(), &code);
    result.started = true;
    result.code = static_cast<int>(code);
    return result;
}

} // namespace launcher
