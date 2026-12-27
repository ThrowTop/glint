#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// What a program plays, as Windows shows it with its volume.
struct MediaSession {
    std::string app; // names the program for controlMedia
    std::string title, artist, album;
    std::string picture; // a file made for this; empty when there is none
    bool playing = false;
    bool current = false; // the one the media keys go to
    double position = 0, duration = 0; // in seconds
};

// Waits for Windows. The pictures are written to the folder.
std::vector<MediaSession> mediaSessions(const std::string& pictureFolder);

// "toggle", "next", "previous", "stop", or "seek" with seconds.
bool controlMedia(const std::string& app, std::string_view action, double value);

} // namespace launcher
