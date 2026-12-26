#pragma once

#include "core/hotkey.h"

#include <functional>
#include <optional>

namespace launcher {

// Receives the shortcut, and what another start of the launcher asks for. For the window's thread, whose message loop
// calls the function.
class Shortcut {
public:
    enum class Request { toggle, show };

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
};

// True for the only launcher of this user. Otherwise the one that runs opens its panel, and this one should end.
bool isOnlyLauncher();

} // namespace launcher
