#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace launcher {

class Extension;

struct ExtensionAction {
    std::string title;
    int function = 0; // in the extension's Lua state
};

struct ExtensionRow {
    std::string title;
    std::string subtitle;
    std::string icon; // an image file
    // The first is what Enter does. Can be empty.
    std::vector<ExtensionAction> actions;
    size_t extension = 0;
    uint64_t query = 0;
};

// Runs the extensions on a thread of its own, which sleeps while there is nothing to do.
class ExtensionHost {
public:
    struct Callbacks {
        // The rows of one extension for a query, and whether they are the last for it. On the host's thread.
        std::function<void(uint64_t query, std::vector<ExtensionRow> rows, bool last)> rows;
        // An error or printed text of an extension. On the host's thread.
        std::function<void(std::string text)> report;
    };

    // Every folder in these with an init.lua is an extension; a later one replaces an earlier one of the same name.
    ExtensionHost(std::vector<std::filesystem::path> folders, Callbacks callbacks);
    // Ends what is running and waits for it.
    ~ExtensionHost();

    // Asks for rows. The numbers have to rise; the work for older ones is given up.
    void query(uint64_t number, std::string text);

    // Does an action of a row. The row has to be from one of the last two queries that gave rows.
    void run(const ExtensionRow& row, size_t action);

private:
    struct Query {
        uint64_t number = 0;
        std::string text;
    };
    struct Run {
        size_t extension = 0;
        uint64_t query = 0;
        int function = 0;
    };

    void work();
    void load();
    void answer(const Query& query);

    std::vector<std::filesystem::path> folders_;
    Callbacks callbacks_;
    std::vector<std::unique_ptr<Extension>> extensions_; // only on the thread

    std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Query> next_;
    std::deque<Run> runs_;
    bool stopping_ = false;
    std::atomic<uint64_t> newest_ = 0;
    std::atomic<bool> stop_ = false;
    std::thread thread_; // last, so everything it uses exists
};

} // namespace launcher
