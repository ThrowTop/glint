#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace launcher {

struct ClipboardEntry {
    std::string id;
    std::string text;  // empty for a picture
    std::string image; // a file made for this
    int64_t time = 0;  // in seconds since 1970
};

// The history that Windows keeps when it is switched on (Win+V), the latest first. Waits for Windows; not for a thread
// with a window. The pictures are written to the folder.
struct ClipboardHistory {
    bool enabled = false;
    std::vector<ClipboardEntry> entries;
};
ClipboardHistory clipboardHistory(const std::string& pictureFolder);

// Puts an entry onto the clipboard again, or takes it out of the history.
bool restoreClipboardEntry(const std::string& id);
bool deleteClipboardEntry(const std::string& id);

// A message in the corner of the screen and in Windows' list.
void notify(const std::string& title, const std::string& text);

} // namespace launcher
