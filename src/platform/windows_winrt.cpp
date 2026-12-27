#include "platform/windows_winrt.h"

#include "core/store.h"
#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Notifications.h>

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <thread>
#include <utility>

namespace launcher {
namespace {

using namespace winrt::Windows::ApplicationModel::DataTransfer;

// These calls want a thread without a window of its own, and wait there.
template <class F> void onOwnThread(F work) {
    // Kept from the first use on, because C++/WinRT keeps objects that live in it.
    static const HRESULT ready = [] {
        CO_MTA_USAGE_COOKIE cookie = nullptr;
        return CoIncrementMTAUsage(&cookie);
    }();
    if (FAILED(ready))
        return;
    std::thread([&] {
        try {
            work();
        } catch (const winrt::hresult_error&) {
            // What was found until then stays.
        }
    }).join();
}

// Writes the picture of an entry into the folder. The name holds the entry's id, so each is written once.
std::string keptPicture(const std::string& id, const DataPackageView& content, const std::filesystem::path& folder) {
    std::string name = id;
    std::erase_if(name, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); });
    // What it is by its first bytes; Windows shows previews only of files with the right ending.
    constexpr std::pair<std::string_view, std::string_view> kinds[] = {
        {"\x89PNG", ".png"}, {"\xFF\xD8", ".jpg"}, {"GIF8", ".gif"}, {"BM", ".bmp"}, {"", ".img"}};
    std::error_code error;
    for (const auto& [beginning, ending] : kinds) {
        const std::filesystem::path file = folder / (name + std::string(ending));
        if (std::filesystem::exists(file, error))
            return toUtf8(file.wstring());
    }
    const auto stream = content.GetBitmapAsync().get().OpenReadAsync().get();
    const auto size = static_cast<uint32_t>(stream.Size());
    winrt::Windows::Storage::Streams::Buffer buffer(size);
    const auto read = stream.ReadAsync(buffer, size, winrt::Windows::Storage::Streams::InputStreamOptions::None).get();
    const std::string_view bytes(reinterpret_cast<const char*>(read.data()), read.Length());
    const auto kind = std::ranges::find_if(kinds, [&](const auto& each) { return bytes.starts_with(each.first); });
    const std::filesystem::path file = folder / (name + std::string(kind->second));
    return !bytes.empty() && replaceFile(file, bytes) ? toUtf8(file.wstring()) : "";
}

ClipboardHistoryItem entryNamed(const std::string& id) {
    const winrt::hstring wanted(toWide(id));
    for (const ClipboardHistoryItem& item : Clipboard::GetHistoryItemsAsync().get().Items()) {
        if (item.Id() == wanted)
            return item;
    }
    return nullptr;
}

} // namespace

ClipboardHistory clipboardHistory(const std::string& pictureFolder) {
    ClipboardHistory history;
    onOwnThread([&] {
        history.enabled = Clipboard::IsHistoryEnabled();
        if (!history.enabled)
            return;
        for (const ClipboardHistoryItem& item : Clipboard::GetHistoryItemsAsync().get().Items()) {
            // One that has gone meanwhile, or whose program does not hand it out, does not cost the others.
            try {
                ClipboardEntry entry{.id = toUtf8(item.Id()), .time = winrt::clock::to_time_t(item.Timestamp())};
                const DataPackageView content = item.Content();
                if (content.Contains(StandardDataFormats::Text()))
                    entry.text = toUtf8(content.GetTextAsync().get());
                else if (content.Contains(StandardDataFormats::Bitmap()))
                    entry.image = keptPicture(entry.id, content, toWide(pictureFolder));
                if (!entry.text.empty() || !entry.image.empty())
                    history.entries.push_back(std::move(entry));
            } catch (const winrt::hresult_error&) {
            }
        }
    });
    return history;
}

bool restoreClipboardEntry(const std::string& id) {
    bool done = false;
    onOwnThread([&] {
        if (const auto entry = entryNamed(id))
            done = Clipboard::SetHistoryItemAsContent(entry) == SetHistoryItemAsContentStatus::Success;
    });
    return done;
}

bool deleteClipboardEntry(const std::string& id) {
    bool done = false;
    onOwnThread([&] {
        if (const auto entry = entryNamed(id))
            done = Clipboard::DeleteItemFromHistory(entry);
    });
    return done;
}

void notify(const std::string& title, const std::string& text) {
    // Windows shows messages only of programs it knows by a name, which is this entry.
    constexpr wchar_t app[] = L"launcher";
    constexpr wchar_t name[] = L"Launcher";
    RegSetKeyValueW(
        HKEY_CURRENT_USER, L"Software\\Classes\\AppUserModelId\\launcher", L"DisplayName", REG_SZ, name, sizeof(name));
    onOwnThread([&] {
        using namespace winrt::Windows::UI::Notifications;
        const auto content = ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);
        const auto lines = content.GetElementsByTagName(L"text");
        lines.Item(0).AppendChild(content.CreateTextNode(toWide(title)));
        lines.Item(1).AppendChild(content.CreateTextNode(toWide(text)));
        ToastNotificationManager::CreateToastNotifier(app).Show(ToastNotification(content));
    });
}

} // namespace launcher
