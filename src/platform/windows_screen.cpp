#include "platform/windows_screen.h"

#include "core/store.h"
#include "platform/windows_actions.h"
#include "platform/windows_text.h"
#include "platform/windows_winrt_thread.h"

#include <windowsx.h>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <format>

namespace launcher {
namespace {

struct Picking {
    HDC screen = nullptr; // a copy from before the window came
    int left = 0, top = 0;
    std::optional<std::string> color;
    bool over = false;
};

LRESULT CALLBACK pickingWindow(HWND window, UINT message, WPARAM w, LPARAM l) {
    const auto picking = reinterpret_cast<Picking*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_LBUTTONUP: {
        POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const COLORREF color = GetPixel(picking->screen, point.x, point.y);
        if (color != CLR_INVALID)
            picking->color = std::format("#{:02x}{:02x}{:02x}", GetRValue(color), GetGValue(color), GetBValue(color));
        picking->over = true;
        return 0;
    }
    case WM_RBUTTONUP: picking->over = true; return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE)
            picking->over = true;
        return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_CROSS)); return TRUE;
    }
    return DefWindowProcW(window, message, w, l);
}

// Runs what the thread's windows get until it is over.
void runMessages(const bool& over, std::stop_token stop) {
    while (!over && !stop.stop_requested()) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}

// The bytes of a clipboard format, with the clipboard open.
std::string clipboardBytes(UINT format) {
    std::string bytes;
    if (const HANDLE data = GetClipboardData(format)) {
        if (const auto content = static_cast<const char*>(GlobalLock(data))) {
            bytes.assign(content, GlobalSize(data));
            GlobalUnlock(data);
        }
    }
    return bytes;
}

// A BMP file is the clipboard's picture with a header before it.
std::string withFileHeader(const std::string& bitmap) {
    BITMAPINFOHEADER info;
    if (bitmap.size() < sizeof(info))
        return "";
    std::memcpy(&info, bitmap.data(), sizeof(info));
    size_t colors = info.biClrUsed ? info.biClrUsed : info.biBitCount <= 8 ? size_t(1) << info.biBitCount : 0;
    if (info.biSize == sizeof(info) && info.biCompression == BI_BITFIELDS)
        colors += 3;
    BITMAPFILEHEADER header{.bfType = 0x4D42};
    header.bfOffBits = static_cast<DWORD>(sizeof(header) + info.biSize + colors * 4);
    header.bfSize = static_cast<DWORD>(sizeof(header) + bitmap.size());
    std::string file(sizeof(header), '\0');
    std::memcpy(file.data(), &header, sizeof(header));
    return file + bitmap;
}

} // namespace

std::optional<std::string> pickColor(std::stop_token stop) {
    // So the pixels are the screen's own on every monitor.
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // The panel fades away first.
    Sleep(200);
    Picking picking{.left = GetSystemMetrics(SM_XVIRTUALSCREEN), .top = GetSystemMetrics(SM_YVIRTUALSCREEN)};
    const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN), height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    const HDC desktop = GetDC(nullptr);
    picking.screen = CreateCompatibleDC(desktop);
    const HBITMAP copy = CreateCompatibleBitmap(desktop, width, height);
    const HGDIOBJ before = SelectObject(picking.screen, copy);
    BitBlt(picking.screen, 0, 0, width, height, desktop, picking.left, picking.top, SRCCOPY);
    ReleaseDC(nullptr, desktop);

    static const ATOM kind = [] {
        const WNDCLASSW description = {.lpfnWndProc = pickingWindow,
            .hInstance = GetModuleHandleW(nullptr),
            .lpszClassName = L"launcher.pick"};
        return RegisterClassW(&description);
    }();
    // As good as invisible, but it gets the click instead of what is below.
    const HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, MAKEINTATOM(kind), L"",
        WS_POPUP, picking.left, picking.top, width, height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (window) {
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&picking));
        SetLayeredWindowAttributes(window, 0, 1, LWA_ALPHA);
        ShowWindow(window, SW_SHOW);
        SetForegroundWindow(window);
        runMessages(picking.over, stop);
        DestroyWindow(window);
    }
    SelectObject(picking.screen, before);
    DeleteObject(copy);
    DeleteDC(picking.screen);
    return picking.color;
}

std::optional<std::string> clipboardPicture(const std::string& folder) {
    bool open = false;
    for (int attempt = 0; attempt < 50 && !(open = OpenClipboard(nullptr)); ++attempt)
        Sleep(10);
    if (!open)
        return std::nullopt;
    const char* ending = ".png";
    std::string bytes = clipboardBytes(RegisterClipboardFormatW(L"PNG"));
    if (!bytes.starts_with("\x89PNG")) {
        ending = ".bmp";
        bytes = withFileHeader(clipboardBytes(CF_DIB));
    }
    CloseClipboard();
    if (bytes.empty())
        return std::nullopt;
    SYSTEMTIME time;
    GetLocalTime(&time);
    const std::filesystem::path file =
        std::filesystem::path(toWide(folder)) / std::format("{:04}-{:02}-{:02} {:02}.{:02}.{:02}{}", time.wYear,
                                                    time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, ending);
    return replaceFile(file, bytes) ? std::optional(toUtf8(file.wstring())) : std::nullopt;
}

std::optional<std::string> captureRegion(const std::string& folder, std::stop_token stop) {
    const DWORD before = GetClipboardSequenceNumber();
    if (!openItem("ms-screenclip:", OpenMode::normal))
        return std::nullopt;
    // Windows does not tell when the owner gives up, but Escape does it.
    for (int waited = 0; waited < 60'000 && !stop.stop_requested(); waited += 30) {
        Sleep(30);
        if (GetClipboardSequenceNumber() != before) {
            // The picture can come a moment after the clipboard was emptied.
            for (int i = 0; i < 20; ++i) {
                if (IsClipboardFormatAvailable(CF_DIB))
                    return clipboardPicture(folder);
                Sleep(25);
            }
            return std::nullopt;
        }
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000)
            return std::nullopt;
    }
    return std::nullopt;
}

std::optional<std::string> textInPicture(const std::string& path) {
    std::optional<std::string> text;
    const auto content = readFile(std::filesystem::path(toWide(path)));
    if (!content)
        return text;
    onOwnThread([&] {
        using namespace winrt::Windows::Graphics::Imaging;
        using namespace winrt::Windows::Media::Ocr;
        using namespace winrt::Windows::Storage::Streams;
        const InMemoryRandomAccessStream stream;
        Buffer buffer(static_cast<uint32_t>(content->size()));
        std::memcpy(buffer.data(), content->data(), content->size());
        buffer.Length(static_cast<uint32_t>(content->size()));
        stream.WriteAsync(buffer).get();
        stream.Seek(0);
        const auto decoder = BitmapDecoder::CreateAsync(stream).get();
        // The small letters of a screen are read better when they are larger.
        const uint32_t width = decoder.OrientedPixelWidth(), height = decoder.OrientedPixelHeight();
        const uint32_t longer = std::max(width, height);
        const double scale = std::min(longer < 2000 ? 2.0 : 1.0, double(OcrEngine::MaxImageDimension()) / longer);
        const BitmapTransform transform;
        transform.ScaledWidth(static_cast<uint32_t>(decoder.PixelWidth() * scale));
        transform.ScaledHeight(static_cast<uint32_t>(decoder.PixelHeight() * scale));
        transform.InterpolationMode(BitmapInterpolationMode::Fant);
        const auto bitmap = decoder
                                .GetSoftwareBitmapAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied,
                                    transform, ExifOrientationMode::RespectExifOrientation,
                                    ColorManagementMode::DoNotColorManage)
                                .get();
        const auto engine = OcrEngine::TryCreateFromUserProfileLanguages();
        if (!engine)
            return;
        std::string all;
        for (const auto& line : engine.RecognizeAsync(bitmap).get().Lines())
            all += toUtf8(line.Text()) + "\n";
        if (!all.empty())
            all.pop_back();
        text = std::move(all);
    });
    return text;
}

} // namespace launcher
