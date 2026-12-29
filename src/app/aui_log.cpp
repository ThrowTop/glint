#include "app/aui_log.h"

#include "core/log.h"

#include <array>
#include <format>

namespace launcher {
namespace {

void read(aui::DiagnosticStream& stream) {
    constexpr uint32_t day = 86'400'000;
    std::array<aui::DiagnosticMessage, 16> messages;
    uint64_t lost = 0;
    while (true) {
        const aui::DiagnosticRead given = stream.read(messages, day);
        for (size_t i = 0; i < given.count; ++i) {
            const aui::DiagnosticLevel level = messages[i].level();
            std::string_view text = messages[i].text();
            if (text.starts_with("aui: "))
                text.remove_prefix(5);
            log::write(level == aui::DiagnosticLevel::Error     ? log::Level::error
                       : level == aui::DiagnosticLevel::Warning ? log::Level::warning
                                                                : log::Level::debug,
                "aui", text);
        }
        if (const uint64_t now = stream.drops().full; now != lost) {
            log::write(log::Level::warning, "aui", std::format("{} messages came too fast and are lost", now - lost));
            lost = now;
        }
        if (given.status == aui::DiagnosticReadStatus::Closed || given.status == aui::DiagnosticReadStatus::Failed)
            return;
    }
}

} // namespace

AuiLog::AuiLog() {
    if (stream_.open())
        reader_ = std::thread([this] { read(stream_); });
}

AuiLog::~AuiLog() {
    if (!reader_.joinable())
        return;
    stream_.close();
    reader_.join();
}

} // namespace launcher
