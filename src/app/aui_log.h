#pragma once

#include "aui.h"

#include <thread>

namespace launcher {

// What AppleUIKit has to say goes to the log while this exists. Its thread sleeps until there is something.
class AuiLog {
public:
    AuiLog();
    ~AuiLog();
    AuiLog(const AuiLog&) = delete;
    AuiLog& operator=(const AuiLog&) = delete;

private:
    aui::DiagnosticStream stream_;
    std::thread reader_;
};

} // namespace launcher
