#include "platform/windows_icons.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>
#include <shobjidl_core.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <optional>
#include <system_error>
#include <unordered_set>

namespace launcher {
namespace {

using Microsoft::WRL::ComPtr;

constexpr const char* controlPanelApp = "shell:AppsFolder\\Microsoft.Windows.ControlPanel";
constexpr const char* settingsApp =
    "shell:AppsFolder\\windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel";

std::string stampOf(const Item& item) {
    if (item.kind == ItemKind::setting || item.path.empty())
        return item.version;
    std::error_code error;
    const auto time = std::filesystem::last_write_time(toWide(item.path), error);
    return error ? std::string() : std::to_string(time.time_since_epoch().count());
}

} // namespace

std::optional<IconPixels> readIcon(const std::string& name) {
    ComPtr<IShellItemImageFactory> factory;
    if (FAILED(SHCreateItemFromParsingName(toWide(name).c_str(), nullptr, IID_PPV_ARGS(&factory))))
        return std::nullopt;
    HBITMAP bitmap = nullptr;
    if (FAILED(factory->GetImage({IconStore::size, IconStore::size}, SIIGBF_ICONONLY, &bitmap)))
        return std::nullopt;
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = IconStore::size;
    info.bmiHeader.biHeight = -IconStore::size; // the top row first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    BITMAP size = {};
    IconPixels pixels(size_t(IconStore::size) * IconStore::size * 4);
    const HDC screen = GetDC(nullptr);
    const bool read =
        GetObjectW(bitmap, sizeof(size), &size) && size.bmWidth == IconStore::size &&
        size.bmHeight == IconStore::size &&
        GetDIBits(screen, bitmap, 0, IconStore::size, pixels.data(), &info, DIB_RGB_COLORS) == IconStore::size;
    ReleaseDC(nullptr, screen);
    DeleteObject(bitmap);
    if (!read)
        return std::nullopt;

    // Windows does not say which of three forms it gives: colors multiplied by the alpha, not multiplied, or no alpha.
    bool anyAlpha = false, multiplied = true;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        const uint8_t alpha = pixels[i + 3];
        anyAlpha = anyAlpha || alpha != 0;
        multiplied = multiplied && std::max({pixels[i], pixels[i + 1], pixels[i + 2]}) <= alpha;
    }
    if (!multiplied) {
        for (size_t i = 0; i < pixels.size(); i += 4) {
            const int alpha = anyAlpha ? pixels[i + 3] : 255;
            for (size_t color = i; color < i + 3; ++color)
                pixels[color] = static_cast<uint8_t>((pixels[color] * alpha + 127) / 255);
            pixels[i + 3] = static_cast<uint8_t>(alpha);
        }
    }
    return pixels;
}

std::string iconKey(const Item& item) {
    if (item.kind == ItemKind::setting)
        return settingsApp;
    if (item.kind == ItemKind::control)
        return controlPanelApp;
    if (item.kind == ItemKind::command)
        return {};
    // An address has only the icon of the browser.
    return item.kind == ItemKind::link && item.path.empty() ? std::string() : item.id;
}

bool updateIcons(IconStore& store, const std::vector<Item>& items, const std::function<bool()>& stop) {
    bool changed = false;
    std::unordered_set<std::string> wanted;
    for (const Item& item : items) {
        if (stop())
            return changed;
        const std::string key = iconKey(item);
        if (key.empty() || !wanted.insert(key).second)
            continue;
        std::string stamp = stampOf(item);
        const IconStore::Icon* const known = store.find(key);
        if (known && known->stamp == stamp)
            continue;
        if (std::optional<IconPixels> pixels = readIcon(key)) {
            store.icons[key] = {std::move(stamp), std::make_shared<const IconPixels>(std::move(*pixels))};
            changed = true;
        }
    }
    return std::erase_if(store.icons, [&](const auto& entry) { return !wanted.contains(entry.first); }) > 0 || changed;
}

} // namespace launcher
