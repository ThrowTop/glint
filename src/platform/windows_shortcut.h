#pragma once

#include "core/hotkey.h"

#include <functional>
#include <optional>
#include <thread>

namespace launcher {

// Receives the shortcut, and what another start of the launcher asks for, on a thread of its own, which sleeps until
// Windows has something for it. AppleUIKit's main thread takes no window messages.
class Shortcut {
public:
    enum class Request { toggle, show };

    // The function is called on that thread.
    explicit Shortcut(std::function<void(Request)> requested);
    ~Shortcut();
    Shortcut(const Shortcut&) = delete;
    Shortcut& operator=(const Shortcut&) = delete;

    // Replaces the one before. False when another program has it; asking again later is allowed.
    bool set(std::optional<Hotkey> hotkey);

private:
    std::function<void(Request)> requested_;
    void* window_ = nullptr;
    std::optional<Hotkey> registered_;
    std::thread thread_;
};

// True for the only launcher of this user. Otherwise the one that runs opens its panel, and this one should end.
bool isOnlyLauncher();

} // namespace launcher
