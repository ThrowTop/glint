#pragma once

#include <algorithm>
#include <chrono>
#include <optional>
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
    // When the program last told its position, as it does on a pause. Nothing if it never does.
    std::optional<std::chrono::system_clock::time_point> told;
};

// Since when what the media keys go to is paused, known only from looking at it now and then.
class MediaPause {
public:
    using Time = std::chrono::system_clock::time_point;
    void saw(const MediaSession& session, Time now) {
        if (session.playing) {
            played_ = now;
            since_.reset();
            return;
        }
        // Some programs go on telling the same position, which does not begin the pause anew.
        if (since_ && app_ == session.app && title_ == session.title && position_ == session.position)
            return;
        app_ = session.app;
        title_ = session.title;
        position_ = session.position;
        since_ = std::min(now, session.told ? std::max(*session.told, played_) : now);
    }
    bool isLong(Time now) const { return since_ && now - *since_ >= std::chrono::minutes(2); }

private:
    std::string app_, title_;
    double position_ = 0;
    Time played_{};
    std::optional<Time> since_;
};

// Waits for Windows. The pictures are written to the folder.
std::vector<MediaSession> mediaSessions(const std::string& pictureFolder);

// "toggle", "next", "previous", "stop", or "seek" with seconds.
bool controlMedia(const std::string& app, std::string_view action, double value);

// Goes to the window of the program, the one that names the title if there are several, or starts it again without one:
// players that only have an icon in the tray show their window then.
bool openPlayer(const std::string& app, const std::string& title);

} // namespace launcher
