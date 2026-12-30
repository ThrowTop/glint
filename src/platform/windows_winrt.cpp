#include "platform/windows_winrt.h"

#include "platform/windows_text.h"
#include "platform/windows_winrt_thread.h"

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.h>


namespace launcher {
void notify(const std::string& title, const std::string& text, const std::string& address) {
    // Windows shows messages only of programs it knows by a name, which is this entry.
    constexpr wchar_t app[] = L"Glint";
    constexpr wchar_t name[] = L"Glint";
    RegSetKeyValueW(
        HKEY_CURRENT_USER, L"Software\\Classes\\AppUserModelId\\Glint", L"DisplayName", REG_SZ, name, sizeof(name));
    onOwnThread([&] {
        using namespace winrt::Windows::UI::Notifications;
        const auto content = ToastNotificationManager::GetTemplateContent(ToastTemplateType::ToastText02);
        const auto lines = content.GetElementsByTagName(L"text");
        lines.Item(0).AppendChild(content.CreateTextNode(toWide(title)));
        lines.Item(1).AppendChild(content.CreateTextNode(toWide(text)));
        if (!address.empty()) {
            const auto toast = content.DocumentElement();
            toast.SetAttribute(L"activationType", L"protocol");
            toast.SetAttribute(L"launch", toWide(address));
        }
        ToastNotificationManager::CreateToastNotifier(app).Show(ToastNotification(content));
    });
}

} // namespace launcher
