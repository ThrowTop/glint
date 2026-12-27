#include "platform/windows_web.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <winhttp.h>

#include <atomic>
#include <format>
#include <memory>

namespace launcher {
namespace {

struct CloseInternet {
    void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
using Internet = std::unique_ptr<void, CloseInternet>;

constexpr size_t largest = 50 << 20;

std::string lastError(std::string_view step) {
    const DWORD error = GetLastError();
    switch (error) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return "the server was not found";
    case ERROR_WINHTTP_CANNOT_CONNECT: return "the server cannot be reached";
    case ERROR_WINHTTP_TIMEOUT: return "no answer in time";
    case ERROR_WINHTTP_SECURE_FAILURE: return "the connection is not safe";
    default: return std::format("{} failed ({})", step, error);
    }
}

} // namespace

WebAnswer fetch(const WebRequest& request, std::stop_token stop) {
    WebAnswer answer;
    const std::wstring address = toWide(request.address);
    URL_COMPONENTS parts{.dwStructSize = sizeof(URL_COMPONENTS)};
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts)) {
        answer.error = "that is not a web address";
        return answer;
    }
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    path = path.substr(0, path.find(L'#'));

    // A generic name: servers refuse requests without one.
    const Internet session(WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    WinHttpSetTimeouts(session.get(), 10000, 10000, 20000, 20000);
    DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_GZIP; // it cannot read what some servers send as deflate
    WinHttpSetOption(session.get(), WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof(decompress));
    const Internet connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
    std::atomic<void*> open =
        connection ? WinHttpOpenRequest(connection.get(), toWide(request.method).c_str(), path.c_str(), nullptr,
                         nullptr, nullptr, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                   : nullptr;
    void* const handle = open;
    if (!handle) {
        answer.error = lastError("connecting");
        return answer;
    }
    // Closing the request is what ends a call that waits.
    // (WinHttpCloseHandle's documentation allows it.) Nothing begins on a closed one: its number can be another's by then.
    const auto usable = [&open] { return open.load() != nullptr; };
    const auto close = [&open] {
        if (void* const now = open.exchange(nullptr))
            WinHttpCloseHandle(now);
    };
    {
        const std::stop_callback ending(stop, close);
        std::wstring headers;
        for (const auto& [name, value] : request.headers)
            headers += toWide(name + ": " + value + "\r\n");
        const auto body = const_cast<char*>(request.body.data());
        const DWORD size = static_cast<DWORD>(request.body.size());
        if (!usable() ||
            !WinHttpSendRequest(
                handle, headers.empty() ? nullptr : headers.c_str(), static_cast<DWORD>(-1), body, size, size, 0) ||
            !usable() || !WinHttpReceiveResponse(handle, nullptr)) {
            answer.error = lastError("the request");
        } else {
            DWORD status = 0, length = sizeof(status);
            if (usable())
                WinHttpQueryHeaders(
                    handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &length, nullptr);
            while (usable()) {
                char part[16384];
                DWORD read = 0;
                if (!WinHttpReadData(handle, part, sizeof(part), &read)) {
                    answer.error = lastError("reading");
                    break;
                }
                if (!read) {
                    answer.status = static_cast<int>(status);
                    break;
                }
                answer.body.append(part, read);
                if (answer.body.size() > largest) {
                    answer.error = "the answer is too large";
                    break;
                }
            }
        }
    }
    close();
    if (stop.stop_requested())
        answer = {.error = "stopped"};
    return answer;
}

} // namespace launcher
