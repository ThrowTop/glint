#include "platform/windows_actions.h"

#include "core/log.h"
#include "core/store.h"
#include "platform/windows_environment.h"
#include "platform/windows_program.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <winternl.h>

#include <objbase.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <format>
#include <functional>
#include <future>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>
#include <thread>

namespace launcher {
namespace {

// Windows can take its time: a drive that sleeps, an administrator's question, a file manager in place of Explorer that
// never tells it is there. So it is asked on a thread of its own.
void inPassing(std::function<bool()> work, Told told) {
    std::thread([work = std::move(work), told = std::move(told)] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const bool worked = work();
        if (told)
            told(worked);
        if (SUCCEEDED(com))
            CoUninitialize();
    }).detach();
}

// What is opened may come to the front by itself. Told to Windows by who asks, before the panel leaves the front: on the
// thread above it could be too late. It holds until the next key or click.
void mayComeToFront() {
    if (!GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0))
        AllowSetForegroundWindow(ASFW_ANY);
}

// What takes longer than this counts as done.
bool inPassing(std::function<bool()> work) {
    const auto promise = std::make_shared<std::promise<bool>>();
    std::future<bool> done = promise->get_future();
    inPassing(std::move(work), [promise](bool worked) { promise->set_value(worked); });
    return done.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready || done.get();
}

// "C:/folder" too: Windows' shell does not take it.
std::wstring withBackslashes(std::wstring target) {
    const bool drive = target.size() > 2 && target[1] == L':' && (target[2] == L'/' || target[2] == L'\\');
    if (drive || target.starts_with(L"//"))
        std::ranges::replace(target, L'/', L'\\');
    return target;
}

bool execute(const std::wstring& file, const std::wstring& arguments, const wchar_t* verb, int show) {
    // A trial runs on a desktop that nobody sees. A browser that started there would take every address opened later, by
    // any program, so it only writes down what it would open.
    if (wchar_t trial[MAX_PATH] = L""; GetEnvironmentVariableW(L"GLINT_DATA", trial, MAX_PATH)) {
        std::ofstream(std::filesystem::path(trial) / L"opened.txt", std::ios::app) << toUtf8(file + L" " + arguments) << '\n';
        return true;
    }
    // In the file's own folder, as from Explorer; some programs look for their parts there.
    const std::filesystem::path path = file;
    const std::wstring folder = path.is_absolute() ? path.parent_path().wstring() : L"";
    // Many programs hand the file to the one that runs already, which could not come to the front by itself.
    if (show == SW_SHOWNORMAL)
        AllowSetForegroundWindow(ASFW_ANY);
    SHELLEXECUTEINFOW info = {.cbSize = sizeof(info)};
    info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpVerb = verb;
    info.lpFile = file.c_str();
    info.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
    info.lpDirectory = folder.empty() ? nullptr : folder.c_str();
    info.nShow = show;
    if (ShellExecuteExW(&info))
        return true;
    // Said here, as whoever asked may not wait for it any more.
    if (const DWORD error = GetLastError(); error == ERROR_CANCELLED) {
        log::write(log::Level::info, "open", toUtf8(file) + ": permission was not given");
    } else {
        wchar_t reason[512] = L"";
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0, reason, 512, nullptr);
        log::write(log::Level::error, "open", std::format("{} did not open: {} ({})", toUtf8(file), toUtf8(reason), error));
    }
    return false;
}

struct ClipboardPart {
    UINT format;
    std::string_view content;
};

// The same thing in several forms.
bool putOnClipboard(std::initializer_list<ClipboardPart> parts) {
    // The clipboard is the same on every desktop, so that of a trial would be the owner's.
    if (GetEnvironmentVariableW(L"GLINT_DATA", nullptr, 0))
        return true;
    // Another program can have the clipboard open for a moment.
    bool open = false;
    for (int attempt = 0; attempt < 10 && !(open = OpenClipboard(nullptr)); ++attempt)
        Sleep(5);
    if (!open)
        return false;
    bool copied = false;
    EmptyClipboard();
    for (const ClipboardPart& part : parts) {
        const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, part.content.size());
        if (!memory)
            continue;
        std::memcpy(GlobalLock(memory), part.content.data(), part.content.size());
        GlobalUnlock(memory);
        if (SetClipboardData(part.format, memory))
            copied = true;
        else
            GlobalFree(memory);
    }
    CloseClipboard();
    return copied;
}

bool putOnClipboard(UINT format, const void* content, size_t bytes) {
    return putOnClipboard({{format, {static_cast<const char*>(content), bytes}}});
}

// The rows of a picture as the clipboard has them (CF_DIB), or nothing.
std::string readBitmap(std::string_view content) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> pixels;
    UINT width = 0, height = 0;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(content.data()), static_cast<UINT>(content.size())));
    if (!stream || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame.Get(), &pixels)) ||
        FAILED(pixels->GetSize(&width, &height)) || !width || !height || uint64_t(width) * height > 250'000'000)
        return {};
    const UINT line = width * 4;
    const BITMAPINFOHEADER header = {.biSize = sizeof(header),
        .biWidth = static_cast<LONG>(width),
        .biHeight = static_cast<LONG>(height), // the last row first, which every program knows
        .biPlanes = 1,
        .biBitCount = 32,
        .biCompression = BI_RGB,
        .biSizeImage = line * height};
    std::string bitmap(sizeof(header) + size_t(line) * height, '\0');
    std::memcpy(bitmap.data(), &header, sizeof(header));
    for (UINT row = 0; row < height; ++row) {
        const WICRect at = {0, static_cast<INT>(row), static_cast<INT>(width), 1};
        char* const to = bitmap.data() + sizeof(header) + size_t(height - 1 - row) * line;
        if (FAILED(pixels->CopyPixels(&at, line, line, reinterpret_cast<BYTE*>(to))))
            return {};
    }
    return bitmap;
}

} // namespace

static std::function<bool()> opening(const std::string& id, OpenMode mode) {
    return [file = withBackslashes(toWide(id)), mode] {
        return execute(file, {}, mode == OpenMode::administrator ? L"runas" : nullptr,
            mode == OpenMode::inBackground ? SW_SHOWMINNOACTIVE : SW_SHOWNORMAL);
    };
}

void openItem(const std::string& id, OpenMode mode, Told told) {
    if (mode != OpenMode::inBackground)
        mayComeToFront();
    inPassing(opening(id, mode), std::move(told));
}

bool openItemAndWait(const std::string& id, OpenMode mode) { return inPassing(opening(id, mode)); }

bool runProgram(const std::string& program, const std::string& arguments, bool hidden) {
    return inPassing([file = toWide(program), rest = toWide(arguments), hidden] {
        return execute(file, rest, nullptr, hidden ? SW_HIDE : SW_SHOWNORMAL);
    });
}

static std::filesystem::path editorProgram(const std::string& name) {
    wchar_t found[32768];
    if (name.empty()) {
        DWORD size = static_cast<DWORD>(std::size(found));
        if (SUCCEEDED(AssocQueryStringW(ASSOCF_INIT_IGNOREUNKNOWN, ASSOCSTR_EXECUTABLE, L".lua", L"open", found, &size)))
            return found;
        return editorProgram("code");
    }
    const std::wstring wide = toWide(name);
    if (SearchPathW(nullptr, wide.c_str(), L".exe", static_cast<DWORD>(std::size(found)), found, nullptr))
        return found;
    if (!SearchPathW(nullptr, wide.c_str(), L".cmd", static_cast<DWORD>(std::size(found)), found, nullptr))
        return {};
    // Visual Studio Code and those made from it put a script into the path. Started from one without a window, they have none.
    const std::filesystem::path script = found;
    std::filesystem::path program = script.parent_path().parent_path() / script.filename();
    program.replace_extension(L".exe");
    std::error_code error;
    return std::filesystem::exists(program, error) ? program : script;
}

void openInEditor(const std::string& editor, const std::vector<std::string>& paths, int line) {
    mayComeToFront();
    inPassing([editor, paths, line] {
        const std::filesystem::path program = editorProgram(editor);
        if (program.empty())
            return false;
        std::vector<std::string> arguments = paths;
        if (line > 0 && paths.size() == 1) {
            std::error_code error;
            const std::string place = std::format("{}:{}", paths.front(), line);
            if (_wcsicmp(program.stem().c_str(), L"zed") == 0)
                arguments = {place};
            else if (std::filesystem::exists(program.parent_path() / L"bin" / program.stem().concat(L".cmd"), error))
                arguments = {"-g", place};
        }
        return execute(program.wstring(), toWide(commandLine(arguments)), nullptr, SW_SHOWNORMAL);
    }, {});
}

static std::function<bool()> showing(const std::string& path) {
    return [file = withBackslashes(toWide(path))] {
        PIDLIST_ABSOLUTE item = nullptr;
        if (FAILED(SHParseDisplayName(file.c_str(), nullptr, &item, 0, nullptr)))
            return false;
        const HRESULT result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        CoTaskMemFree(item);
        return SUCCEEDED(result);
    };
}

void showInFolder(const std::string& path, Told told) {
    mayComeToFront();
    inPassing(showing(path), std::move(told));
}

bool showInFolderAndWait(const std::string& path) { return inPassing(showing(path)); }

bool copyText(std::string_view text) {
    const std::wstring wide = toWide(text);
    return putOnClipboard(CF_UNICODETEXT, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
}

bool copyFiles(const std::vector<std::string>& paths) {
    const DROPFILES header{.pFiles = sizeof(DROPFILES), .fWide = TRUE};
    std::string content(reinterpret_cast<const char*>(&header), sizeof(header));
    // Each path ends with a zero, and the list with another.
    for (const std::string& path : paths) {
        const std::wstring wide = toWide(path);
        content.append(reinterpret_cast<const char*>(wide.c_str()), (wide.size() + 1) * sizeof(wchar_t));
    }
    content.append(sizeof(wchar_t), '\0');
    static const UINT effect = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    const DWORD copy = DROPEFFECT_COPY;
    return !paths.empty() &&
           putOnClipboard({{CF_HDROP, content}, {effect, {reinterpret_cast<const char*>(&copy), sizeof(copy)}}});
}

std::vector<std::string> missingFiles(const std::vector<std::string>& paths) {
    std::vector<std::string> missing;
    for (const std::string& path : paths) {
        std::wstring wide = toWide(path);
        if (wide.size() >= MAX_PATH - 12 && wide.size() > 2 && wide[1] == L':')
            wide = L"\\\\?\\" + wide; // otherwise too long
        // One that is there but not for this user is not missing.
        if (GetFileAttributesW(wide.c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() != ERROR_ACCESS_DENIED &&
            GetLastError() != ERROR_SHARING_VIOLATION)
            missing.push_back(path);
    }
    return missing;
}

bool copyPicture(const std::string& path) {
    const auto content = readFile(std::filesystem::path(toWide(path)));
    return content && copyPictureContent(*content);
}

bool copyPictureContent(std::string_view content) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const std::string bitmap = readBitmap(content);
    if (SUCCEEDED(com))
        CoUninitialize();
    if (bitmap.empty())
        return false;
    // Transparent parts are only kept in a PNG.
    if (content.starts_with("\x89PNG")) {
        static const UINT png = RegisterClipboardFormatW(L"PNG");
        return putOnClipboard({{png, content}, {CF_DIB, bitmap}});
    }
    return putOnClipboard(CF_DIB, bitmap.data(), bitmap.size());
}

bool recycle(const std::string& path) {
    std::wstring wide = toWide(path);
    wide.push_back(L'\0'); // the list of files ends with a second zero
    SHFILEOPSTRUCTW operation = {.wFunc = FO_DELETE, .pFrom = wide.c_str()};
    // Asked with FOF_WANTNUKEWARNING, Windows says no in silence where it would delete for good.
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | FOF_WANTNUKEWARNING;
    return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
}

bool moveFile(const std::string& from, const std::string& to) {
    return MoveFileExW(toWide(from).c_str(), toWide(to).c_str(), MOVEFILE_COPY_ALLOWED);
}

// What Windows tells at once of all processes, and the documented functions only for those that may be asked.
struct ProcessCounts {
    uint64_t memory = 0;    // the private working set
    uint64_t created = 0;   // when it started, as another process can get the same number later
    uint64_t processor = 0; // the time it has used, in 100 ns, on all processors together
};

// Empty when Windows does not tell.
static std::map<uint32_t, ProcessCounts> processCounts() {
    static const auto ask = reinterpret_cast<decltype(&NtQuerySystemInformation)>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation")));
    std::map<uint32_t, ProcessCounts> counts;
    if (!ask)
        return counts;
    std::vector<std::byte> buffer(1 << 20);
    ULONG size = 0;
    NTSTATUS status = 0;
    // More can have started since it told the size.
    for (int i = 0; i < 5; ++i) {
        status = ask(SystemProcessInformation, buffer.data(), static_cast<ULONG>(buffer.size()), &size);
        if (status != static_cast<NTSTATUS>(0xC0000004)) // STATUS_INFO_LENGTH_MISMATCH
            break;
        buffer.resize(std::max<size_t>(size, buffer.size()) + (256 << 10));
    }
    if (status < 0)
        return counts;
    for (size_t at = 0;;) {
        SYSTEM_PROCESS_INFORMATION process;
        std::memcpy(&process, buffer.data() + at, sizeof(process));
        // What winternl.h calls reserved, since Windows Vista: WorkingSetPrivateSize, two counts of 4 bytes, CycleTime,
        // CreateTime, UserTime and KernelTime.
        uint64_t fields[6];
        static_assert(sizeof(fields) == sizeof(process.Reserved1));
        std::memcpy(fields, process.Reserved1, sizeof(fields));
        counts[static_cast<uint32_t>(reinterpret_cast<uintptr_t>(process.UniqueProcessId))] = {
            fields[0], fields[3], fields[4] + fields[5]};
        if (!process.NextEntryOffset)
            return counts;
        at += process.NextEntryOffset;
    }
}

namespace {

// Windows' performance counters of the graphics card. Loaded only while they are asked, so nothing of it stays in memory.
class GraphicsCounters {
public:
    GraphicsCounters() : library_(LoadLibraryExW(L"pdh.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        const auto open = function<decltype(&PdhOpenQueryW)>("PdhOpenQueryW");
        const auto add = function<decltype(&PdhAddEnglishCounterW)>("PdhAddEnglishCounterW");
        collect_ = function<decltype(&PdhCollectQueryData)>("PdhCollectQueryData");
        read_ = function<decltype(&PdhGetFormattedCounterArrayW)>("PdhGetFormattedCounterArrayW");
        close_ = function<decltype(&PdhCloseQuery)>("PdhCloseQuery");
        if (!open || !add || !collect_ || !read_ || !close_ || open(nullptr, 0, &query_) != ERROR_SUCCESS) {
            query_ = nullptr;
            return;
        }
        if (add(query_, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter_) != ERROR_SUCCESS)
            counter_ = nullptr;
    }
    ~GraphicsCounters() {
        if (query_)
            close_(query_);
        if (library_)
            FreeLibrary(library_);
    }
    GraphicsCounters(const GraphicsCounters&) = delete;
    GraphicsCounters& operator=(const GraphicsCounters&) = delete;

    void collect() const {
        if (counter_)
            collect_(query_);
    }

    // Between the last two times it was collected.
    void read(std::map<uint32_t, ProcessUse>& uses) const {
        DWORD size = 0, count = 0;
        if (!counter_ || read_(counter_, PDH_FMT_DOUBLE, &size, &count, nullptr) != static_cast<PDH_STATUS>(PDH_MORE_DATA))
            return;
        // The names are behind the values, in the same memory.
        std::vector<PDH_FMT_COUNTERVALUE_ITEM_W> items(size / sizeof(PDH_FMT_COUNTERVALUE_ITEM_W) + 1);
        size = static_cast<DWORD>(items.size() * sizeof(items[0]));
        if (read_(counter_, PDH_FMT_DOUBLE, &size, &count, items.data()) != ERROR_SUCCESS)
            return;
        for (DWORD i = 0; i < count; ++i) {
            // "pid_1234_luid_..._engtype_3D", one for each part of each card.
            constexpr std::wstring_view start = L"pid_";
            const std::wstring_view name = items[i].szName;
            const PDH_FMT_COUNTERVALUE& value = items[i].FmtValue;
            if (!name.starts_with(start) || (value.CStatus != PDH_CSTATUS_VALID_DATA && value.CStatus != PDH_CSTATUS_NEW_DATA) ||
                value.doubleValue <= 0)
                continue;
            double& graphics = uses[static_cast<uint32_t>(wcstoul(name.data() + start.size(), nullptr, 10))].graphics;
            graphics = std::max(graphics, std::min(value.doubleValue / 100, 1.0));
        }
    }

private:
    template <class Function>
    Function function(const char* name) const {
        return library_ ? reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(library_, name))) : nullptr;
    }

    HMODULE library_;
    decltype(&PdhCollectQueryData) collect_ = nullptr;
    decltype(&PdhGetFormattedCounterArrayW) read_ = nullptr;
    decltype(&PdhCloseQuery) close_ = nullptr;
    PDH_HQUERY query_ = nullptr;
    PDH_HCOUNTER counter_ = nullptr;
};

} // namespace

std::map<uint32_t, ProcessUse> processUse(double seconds, std::stop_token stop) {
    std::map<uint32_t, ProcessUse> uses;
    const GraphicsCounters graphics;
    graphics.collect();
    const std::map<uint32_t, ProcessCounts> before = processCounts();
    const auto start = std::chrono::steady_clock::now();
    std::mutex mutex;
    std::condition_variable_any wake;
    std::unique_lock lock(mutex);
    wake.wait_for(lock, stop, std::chrono::duration<double>(seconds), [] { return false; });
    if (stop.stop_requested())
        return uses;
    const std::map<uint32_t, ProcessCounts> after = processCounts();
    const std::chrono::duration<double, std::ratio<1, 10'000'000>> passed = std::chrono::steady_clock::now() - start;
    graphics.collect();
    graphics.read(uses);
    const double all = passed.count() * GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    for (const auto& [id, now] : after) {
        const auto then = before.find(id);
        // 0 is what nobody uses.
        if (!id || then == before.end() || then->second.created != now.created || now.processor <= then->second.processor)
            continue;
        uses[id].processor = std::min(static_cast<double>(now.processor - then->second.processor) / all, 1.0);
    }
    return uses;
}

bool hasProgram(const std::string& name) {
    const std::wstring wide = toWide(name);
    const auto in = [&](const wchar_t* folders) { return SearchPathW(folders, wide.c_str(), L".exe", 0, nullptr, nullptr) != 0; };
    if (in(nullptr))
        return true;
    // An installer can have changed PATH without announcing it, and then this process does not have it yet.
    const Environment now = windowsEnvironment();
    const auto path = now.find(L"Path");
    if (path == now.end() || !in(path->second.c_str()))
        return false;
    const auto mine = environmentVariable("Path");
    SetEnvironmentVariableW(L"Path", (mine ? toWide(*mine) + L";" : std::wstring()).append(path->second).c_str());
    return true;
}

std::vector<Process> runningProcesses() {
    std::vector<Process> processes;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return processes;
    const std::map<uint32_t, ProcessCounts> counts = processCounts();
    PROCESSENTRY32W entry = {.dwSize = sizeof(entry)};
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        Process process = {entry.th32ProcessID, toUtf8(entry.szExeFile), "", 0};
        if (const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process.id)) {
            PROCESS_MEMORY_COUNTERS_EX memory = {.cb = sizeof(memory)};
            if (GetProcessMemoryInfo(handle, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory))) {
                process.known = true;
                const auto count = counts.find(process.id);
                process.memory = count != counts.end() ? count->second.memory : memory.PrivateUsage;
            }
            wchar_t path[1024];
            DWORD length = 1024;
            if (QueryFullProcessImageNameW(handle, 0, path, &length))
                process.path = toUtf8({path, length});
            CloseHandle(handle);
        }
        processes.push_back(std::move(process));
    }
    CloseHandle(snapshot);
    return processes;
}

bool endProcess(uint32_t id, std::string_view name) {
    const HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process)
        return false;
    wchar_t path[MAX_PATH * 2];
    DWORD length = static_cast<DWORD>(std::size(path));
    bool ended = false;
    if (QueryFullProcessImageNameW(process, 0, path, &length)) {
        const std::wstring_view full(path, length);
        ended = toUtf8(full.substr(full.find_last_of(L'\\') + 1)) == name && TerminateProcess(process, 1);
    }
    CloseHandle(process);
    return ended;
}

} // namespace launcher
