#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace launcher {

struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels; // as IconPixels
};

// What there is to see of a file: a picture or its text, and some facts.
struct FilePreview {
    std::shared_ptr<const Picture> picture; // of an image, a video, a document; else the icon
    bool icon = false;
    std::string text; // the beginning
    std::vector<std::pair<std::string, std::string>> facts;
};

// Needs COM and can take a while. The size is that of the longer side in pixels.
FilePreview previewFile(const std::string& path, int size);

std::string sizeText(uint64_t bytes); // "1.2 MB"

} // namespace launcher
