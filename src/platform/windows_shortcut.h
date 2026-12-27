#pragma once

#include "core/hotkey.h"
#include "core/pick_list.h"
#include "platform/windows_command.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace launcher {

// Receives the shortcuts, and what another start of the launcher asks for, on a thread of its own, which sleeps until
// Windows has something for it. AppleUIKit's main thread takes no window messages.
class Shortcut {
public:
    struct Request {
        size_t shortcut = 0; // its place in the list given to set
        // Another start of the launcher asks for this, instead of a shortcut: to open, toggle, run or pick.
        std::optional<Task> task{};
        std::string text{};
        std::shared_ptr<const Pick> pick{};
        unsigned long process = 0; // that asks and waits
        // Tells it what came of it, when it waits for that. From any thread.
        std::function<void(Answer, size_t)> answer{};
    };

    // The function is called on that thread.
    explicit Shortcut(std::function<void(Request)> requested);
    ~Shortcut();
    Shortcut(const Shortcut&) = delete;
    Shortcut& operator=(const Shortcut&) = delete;

    // Replaces those before. Says of each whether it works: another program can have it. Asking again later is allowed.
    std::vector<bool> set(const std::vector<Hotkey>& hotkeys);

private:
    std::function<void(Request)> requested_;
    void* window_ = nullptr;
    std::vector<Hotkey> registered_; // empty unless all work
    size_t given_ = 0;
    std::thread thread_;
};

// Lets this program come to the front just after, as if it had been given the last input. Only for one that was asked for
// by another program: that one often has no such right to pass on.
void earnForeground();

} // namespace launcher
