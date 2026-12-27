#pragma once

#include "core/hotkey.h"

#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace launcher {

// Receives the shortcuts, and what another start of the launcher asks for, on a thread of its own, which sleeps until
// Windows has something for it. AppleUIKit's main thread takes no window messages.
class Shortcut {
public:
    struct Request {
        // Another start of the launcher asks, instead of a shortcut.
        bool show = false;
        std::string query{}; // to put into the field then
        size_t shortcut = 0; // its place in the list given to set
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

// What another program wants typed: "glint.exe --query text". Empty without that.
std::string queryOf(const std::wstring& commandLine);

// True for the only launcher of this user. Otherwise the one that runs opens its panel, with the query if there is one,
// and this one should end.
bool isOnlyLauncher(const std::string& query);

// Lets this program come to the front just after, as if it had been given the last input. Only for one that was asked for
// by another program: that one often has no such right to pass on.
void earnForeground();

} // namespace launcher
