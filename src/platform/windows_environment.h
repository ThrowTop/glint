#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>

namespace launcher {

struct VariableNameOrder {
    bool operator()(const std::wstring& a, const std::wstring& b) const; // Windows takes "Path" and "PATH" for the same
};
using Environment = std::map<std::wstring, std::wstring, VariableNameOrder>;

// Fills in every %name% that is among them. One that is not stays as it is.
void expandVariables(Environment& variables);

// The variables as Windows has them now, for a program that is started anew. Empty when they cannot be read.
Environment windowsEnvironment();

// Gives this process the variables of now. Those that were in before and are gone from now go here too; what this process
// was given besides Windows' own stays, and GLINT_DATA always does.
void takeEnvironment(const Environment& before, const Environment& now);

// A variable of this process. Not getenv, which has the values from the start of the process.
std::optional<std::string> environmentVariable(const std::string& name);

// Follows the changes that Windows announces, on the thread that makes it, which has to receive messages. Announcements
// go to top-level windows only, so it has one, never shown.
class EnvironmentWatch {
public:
    explicit EnvironmentWatch(std::function<Environment()> read = windowsEnvironment);
    ~EnvironmentWatch();
    EnvironmentWatch(const EnvironmentWatch&) = delete;
    EnvironmentWatch& operator=(const EnvironmentWatch&) = delete;

    void* window() const { return window_; }
    void announced();
    void refresh();

private:
    std::function<Environment()> read_;
    Environment before_;
    void* window_ = nullptr;
    bool waiting_ = false;
};

} // namespace launcher
