#include "platform/windows_preview.h"

#include "platform/windows_clipboard.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shobjidl_core.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>

namespace launcher {
namespace {

std::shared_ptr<const Picture> pictureOf(const std::wstring& path, int size, SIIGBF how) {
    Microsoft::WRL::ComPtr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->GetImage({size, size}, how, &bitmap)))
        return nullptr;
    auto picture = std::make_shared<Picture>();
    BITMAP given = {};
    GetObjectW(bitmap, sizeof(given), &given);
    picture->width = given.bmWidth;
    picture->height = given.bmHeight;
    picture->pixels.resize(static_cast<size_t>(given.bmWidth) * given.bmHeight * 4);
    BITMAPINFO info = {};
    info.bmiHeader = {.biSize = sizeof(info.bmiHeader),
        .biWidth = given.bmWidth,
        .biHeight = -given.bmHeight, // the top row first
        .biPlanes = 1,
        .biBitCount = 32,
        .biCompression = BI_RGB};
    const HDC screen = GetDC(nullptr);
    const int read = GetDIBits(screen, bitmap, 0, given.bmHeight, picture->pixels.data(), &info, DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);
    DeleteObject(bitmap);
    if (read != given.bmHeight || !read)
        return nullptr;
    // Either with an alpha that the colors are multiplied by, or without any.
    std::vector<uint8_t>& pixels = picture->pixels;
    bool any = false;
    for (size_t i = 3; i < pixels.size() && !any; i += 4)
        any = pixels[i] != 0;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        if (!any)
            pixels[i + 3] = 255;
        for (size_t color = i; color < i + 3; ++color)
            pixels[color] = std::min(pixels[color], pixels[i + 3]);
    }
    return picture;
}

// The same from the content of an image file.
std::shared_ptr<const Picture> pictureIn(std::string_view content, int size) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICBitmapSource> pixels;
    UINT width = 0, height = 0;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(content.data()), static_cast<UINT>(content.size())));
    if (!stream || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) || !width || !height)
        return nullptr;
    const double scale = std::min(1.0, static_cast<double>(size) / std::max(width, height));
    width = std::max(1u, static_cast<UINT>(width * scale));
    height = std::max(1u, static_cast<UINT>(height * scale));
    auto picture = std::make_shared<Picture>();
    picture->width = static_cast<int>(width);
    picture->height = static_cast<int>(height);
    picture->pixels.resize(static_cast<size_t>(width) * height * 4);
    if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), width, height, WICBitmapInterpolationModeFant)) ||
        FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, scaler.Get(), &pixels)) ||
        FAILED(pixels->CopyPixels(nullptr, width * 4, static_cast<UINT>(picture->pixels.size()), picture->pixels.data())))
        return nullptr;
    return picture;
}

// The beginning of a file when it is text, in UTF-8 or UTF-16.
std::string beginningOf(const std::filesystem::path& path) {
    std::string text(48 * 1024, '\0');
    std::ifstream file(path, std::ios::binary);
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(std::max<std::streamsize>(file.gcount(), 0)));
    if (text.starts_with("\xFF\xFE"))
        return toUtf8({reinterpret_cast<const wchar_t*>(text.data()) + 1, text.size() / 2 - 1});
    if (text.starts_with("\xEF\xBB\xBF"))
        text.erase(0, 3);
    if (text.contains('\0'))
        return "";
    // A letter can be cut in two at the end. Anything else that is wrong there means another encoding.
    for (int cut = 0; cut < 4; ++cut) {
        if (text.empty() ||
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0))
            break;
        text.pop_back();
        if (cut == 3)
            return "";
    }
    std::erase(text, '\r');
    // Long lines and tabs cost much and show little.
    std::string shown;
    size_t column = 0, lines = 0;
    for (const char c : text) {
        if (c == '\n') {
            if (++lines == 400)
                break;
            column = 0;
        } else {
            // Letters, not bytes, so none is cut in two.
            column += (c & 0xC0) != 0x80;
            if (column > 400)
                continue;
        }
        if (c == '\t')
            shown += "    ";
        else
            shown += c;
    }
    return shown;
}

std::string contentOf(const std::filesystem::path& folder, size_t& count) {
    std::vector<std::string> folders, files;
    std::error_code error;
    for (std::filesystem::directory_iterator entry(folder, error);
        !error && entry != std::filesystem::directory_iterator() && count < 5000; entry.increment(error)) {
        ++count;
        std::error_code ignored;
        const bool isFolder = entry->is_directory(ignored);
        std::vector<std::string>& into = isFolder ? folders : files;
        if (into.size() < 60)
            into.push_back(toUtf8(entry->path().filename().wstring()) + (isFolder ? "\\" : ""));
    }
    std::string text;
    folders.append_range(files);
    for (const std::string& name : folders)
        text += name + "\n";
    return text;
}

} // namespace

std::string sizeText(uint64_t bytes) {
    constexpr const char* units[] = {"bytes", "KB", "MB", "GB", "TB"};
    double number = static_cast<double>(bytes);
    size_t unit = 0;
    for (; number >= 1000 && unit < 4; ++unit)
        number /= 1024;
    return unit && number < 10 ? std::format("{:.1f} {}", number, units[unit])
                               : std::format("{:.0f} {}", number, units[unit]);
}

FilePreview previewFile(const std::string& path, int size) {
    FilePreview preview;
    const std::wstring wide = toWide(path);
    const std::filesystem::path file(wide);
    // Of the clipboard history. Windows cannot read these.
    if (isProtected(file)) {
        if (const auto content = readProtected(file)) {
            preview.picture = pictureIn(*content, size);
            preview.facts = {{"Kind", "Picture"}, {"Size", sizeText(content->size())}};
        }
        return preview;
    }
    std::error_code error;
    const bool folder = std::filesystem::is_directory(file, error);
    if (!folder)
        preview.picture = pictureOf(wide, size, static_cast<SIIGBF>(SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK));
    if (!preview.picture) {
        size_t count = 0;
        preview.text = folder ? contentOf(file, count) : beginningOf(file);
        if (folder)
            preview.facts.push_back({"Content", count == 5000 ? "over 5000" : std::to_string(count)});
        preview.picture = pictureOf(wide, 256, SIIGBF_ICONONLY);
        preview.icon = true;
    }
    SHFILEINFOW kind = {};
    if (SHGetFileInfoW(wide.c_str(), 0, &kind, sizeof(kind), SHGFI_TYPENAME) && *kind.szTypeName)
        preview.facts.insert(preview.facts.begin(), {"Kind", toUtf8(kind.szTypeName)});
    if (const auto bytes = std::filesystem::file_size(file, error); !folder && !error)
        preview.facts.push_back({"Size", sizeText(bytes)});
    if (const auto time = std::filesystem::last_write_time(file, error); !error) {
        const auto seconds = std::chrono::clock_cast<std::chrono::system_clock>(time);
        const std::time_t whole = std::chrono::system_clock::to_time_t(seconds);
        std::tm local = {};
        localtime_s(&local, &whole);
        preview.facts.push_back({"Changed", std::format("{:04}-{:02}-{:02} {:02}:{:02}", local.tm_year + 1900,
                                                local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min)});
    }
    return preview;
}

} // namespace launcher
