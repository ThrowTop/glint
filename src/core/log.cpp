#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <share.h>
#include <system_error>
#include <utility>

namespace launcher::log {
namespace {

constexpr size_t keptLines = 2000, longestText = 8000;
constexpr uintmax_t largestFile = 1'000'000;

struct State {
    std::mutex mutex;
    std::FILE* file = nullptr;
    std::filesystem::path path;
    uintmax_t size = 0;
    std::deque<Line> lines;
    uint64_t next = 1;
    std::shared_ptr<const std::function<void()>> written;
};

// Never destroyed: other threads can still write at the end.
State& state() {
    static State* const all = new State;
    return *all;
}

void openFile(State& all) {
    std::error_code error;
    all.size = std::filesystem::file_size(all.path, error);
    if (error)
        all.size = 0;
    if (all.size > largestFile) {
        std::filesystem::path old = all.path;
        std::filesystem::rename(all.path, old.replace_extension(L".old.log"), error);
        if (!error)
            all.size = 0;
    }
    all.file = _wfsopen(all.path.c_str(), L"ab", _SH_DENYNO); // others can read it meanwhile
}

void closeFile(State& all) {
    if (all.file)
        std::fclose(std::exchange(all.file, nullptr));
}

std::string_view nameOf(Level level) {
    switch (level) {
    case Level::debug: return "debug";
    case Level::info: return "info";
    case Level::warning: return "warning";
    case Level::error: break;
    }
    return "error";
}

std::string timeNow() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    const auto part = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm local{};
    localtime_s(&local, &seconds);
    return std::format("{:02}:{:02}:{:02}.{:03}", local.tm_hour, local.tm_min, local.tm_sec, part);
}

} // namespace

void open(const std::filesystem::path& file) {
    State& all = state();
    const std::lock_guard lock(all.mutex);
    closeFile(all);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    all.path = file;
    openFile(all);
}

void close() {
    State& all = state();
    const std::lock_guard lock(all.mutex);
    closeFile(all);
    all.path.clear();
}

std::filesystem::path path() {
    State& all = state();
    const std::lock_guard lock(all.mutex);
    return all.file ? all.path : std::filesystem::path();
}

void write(Level level, std::string_view area, std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.remove_suffix(1);
    const bool cut = text.size() > longestText;
    if (cut) {
        size_t end = longestText;
        while (end && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) // not within a letter
            --end;
        text = text.substr(0, end);
    }
    Line line{
        .level = level, .text = std::format("{} {} [{}] {}{}", timeNow(), nameOf(level), area, text, cut ? "…" : "")};
    State& all = state();
    std::shared_ptr<const std::function<void()>> written;
    {
        const std::lock_guard lock(all.mutex);
        if (all.file) {
            if (all.size > largestFile) {
                closeFile(all);
                openFile(all);
            }
            if (all.file) {
                std::fwrite(line.text.data(), 1, line.text.size(), all.file);
                std::fputc('\n', all.file);
                std::fflush(all.file);
                all.size += line.text.size() + 1;
            }
        }
        line.id = all.next++;
        all.lines.push_back(std::move(line));
        if (all.lines.size() > keptLines)
            all.lines.pop_front();
        written = all.written;
    }
    if (written)
        (*written)();
}

std::vector<Line> lines() {
    State& all = state();
    const std::lock_guard lock(all.mutex);
    return {all.lines.begin(), all.lines.end()};
}

std::string problems() {
    struct Problem {
        std::string first; // with its time
        size_t count = 0;
    };
    std::vector<Problem> found;
    std::map<std::string, size_t, std::less<>> known; // without the time
    for (Line& line : lines()) {
        if (line.level < Level::warning)
            continue;
        const auto [at, isNew] = known.try_emplace(line.text.substr(line.text.find(' ') + 1), found.size());
        if (isNew)
            found.push_back({std::move(line.text)});
        ++found[at->second].count;
    }
    std::string text;
    for (const Problem& problem : found)
        text += problem.count > 1 ? std::format("{} ({} times)\n", problem.first, problem.count) : problem.first + "\n";
    return text;
}

void onWrite(std::function<void()> function) {
    State& all = state();
    const std::lock_guard lock(all.mutex);
    all.written = function ? std::make_shared<const std::function<void()>>(std::move(function)) : nullptr;
}

} // namespace launcher::log
