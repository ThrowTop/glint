#pragma once

#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace launcher {

struct WebRequest {
    std::string address;
    std::string method = "GET";
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
};

struct WebAnswer {
    int status = 0; // 0 when there was no answer; then error says why
    std::string body;
    std::string error;
};

// Waits for the whole answer, at most 20 seconds for each step and 50 MB. Ends early when asked to stop.
WebAnswer fetch(const WebRequest& request, std::stop_token stop);

} // namespace launcher
