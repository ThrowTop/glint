#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace launcher {

// What a program plays on one device, as Windows' volume mixer shows it.
struct AudioSession {
    std::string id;     // names it for setAudio
    uint32_t process = 0;
    std::string path;   // of the program; empty for Windows' own sounds and for what may not be asked
    std::string name;   // as the program or Windows calls it; often empty
    std::string device; // "Speakers (Realtek)"
    double volume = 1;  // 0 to 1, of the device's
    bool muted = false;
    bool active = false; // something plays right now
    bool system = false; // Windows' own sounds
};

// Of all devices that sound can come from.
std::vector<AudioSession> audioSessions();

// Sets what is given, for the sessions with these ids. False when none is there any more.
bool setAudio(const std::vector<std::string>& ids, std::optional<double> volume, std::optional<bool> muted);

} // namespace launcher
