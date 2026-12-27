#pragma once

#include "aui.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace launcher {

// What a row that names files shows of them: whether they are still there, and the icon or a small picture of the first.
// Each drive or server is read on a thread of its own, which ends when nothing is left to read there, so one that sleeps or
// does not answer holds up only its own files. For the main thread.
class RowFiles {
public:
    struct Seen {
        bool known = false; // the rest is only then
        size_t missing = 0;
        aui::NSImage image;
        bool picture = false; // the image is what is in the file, not its icon
    };

    // The function is called on the main thread when there is more to show.
    explicit RowFiles(std::function<void()> changed);
    ~RowFiles();
    RowFiles(const RowFiles&) = delete;
    RowFiles& operator=(const RowFiles&) = delete;

    const Seen& find(const std::vector<std::string>& paths);
    // Forgets all: next time the files can be other ones.
    void closed();

    // From its name only.
    static bool isPicture(const std::string& path);

private:
    struct Work;
    static void read(const std::shared_ptr<Work>& work, const std::wstring& place);
    void take();

    std::function<void()> changed_;
    std::unordered_map<std::string, Seen> seen_;
    std::shared_ptr<Work> work_;
};

} // namespace launcher
