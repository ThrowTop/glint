#include "platform/windows_winrt.h"

#include "platform/windows_text.h"

#include <windows.h>

#include <objbase.h>

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Notifications.h>

#include <filesystem>
#include <fstream>
#include <thread>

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
            ClipboardEntry entry{.id = toUtf8(item.Id()), .time = winrt::clock::to_time_t(item.Timestamp())};
            const DataPackageView content = item.Content();
            if (content.Contains(StandardDataFormats::Text())) {
                entry.text = toUtf8(content.GetTextAsync().get());
            } else if (content.Contains(StandardDataFormats::Bitmap())) {
                // The name holds the entry's id, so each is written once.
                std::string name = entry.id;
                std::erase_if(name, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); });
                const std::filesystem::path file = std::filesystem::path(toWide(pictureFolder)) / (name + ".img");
                std::error_code error;
                if (!std::filesystem::exists(file, error)) {
                    std::filesystem::create_directories(file.parent_path(), error);
                    const auto stream = content.GetBitmapAsync().get().OpenReadAsync().get();
                    const auto size = static_cast<uint32_t>(stream.Size());
                    winrt::Windows::Storage::Streams::Buffer buffer(size);
                    stream.ReadAsync(buffer, size, winrt::Windows::Storage::Streams::InputStreamOptions::None).get();
                    std::ofstream(file, std::ios::binary)
                        .write(reinterpret_cast<const char*>(buffer.data()), buffer.Length());
                }
                entry.image = toUtf8(file.wstring());
            }
            if (!entry.text.empty() || !entry.image.empty())
                history.entries.push_back(std::move(entry));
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
