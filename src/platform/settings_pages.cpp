#include "platform/windows_index.h"

namespace launcher {
namespace {

struct Page {
    const char* link; // after "ms-settings:"
    const char* title;
    const char* keywords;
};

// In English, as the owner's Windows is.
constexpr Page pages[] = {
    {"display", "Display", "monitor screen resolution scale brightness"},
    {"display-advanced", "Advanced Display", "refresh rate hz monitor"},
    {"display-advancedgraphics", "Graphics", "gpu hags vrr"},
    {"display-hdr", "HDR", "color"},
    {"nightlight", "Night Light", "blue"},
    {"sound", "Sound", "audio volume speaker headphones microphone"},
    {"sound-devices", "All Sound Devices", "audio microphone"},
    {"apps-volume", "Volume Mixer", "audio sound"},
    {"notifications", "Notifications", ""},
    {"quiethours", "Focus", "do not disturb"},
    {"powersleep", "Power", "sleep battery energy"},
    {"storagesense", "Storage", "disk space"},
    {"storagepolicies", "Storage Sense", "disk cleanup"},
    {"savelocations", "Where New Content Is Saved", "drive"},
    {"multitasking", "Multitasking", "snap alt tab desktops"},
    {"project", "Projecting to This PC", "cast"},
    {"remotedesktop", "Remote Desktop", "rdp"},
    {"clipboard", "Clipboard", "history"},
    {"about", "About This PC", "system specifications rename version"},
    {"activation", "Activation", "license product key"},
    {"troubleshoot", "Troubleshoot", ""},
    {"recovery", "Recovery", "reset advanced startup bios"},
    {"bluetooth", "Bluetooth", "devices"},
    {"connecteddevices", "Devices", "bluetooth usb"},
    {"printers", "Printers & Scanners", ""},
    {"mousetouchpad", "Mouse", "pointer speed"},
    {"devices-touchpad", "Touchpad", ""},
    {"typing", "Typing", "autocorrect"},
    {"pen", "Pen & Windows Ink", ""},
    {"autoplay", "AutoPlay", "usb"},
    {"usb", "USB", ""},
    {"mobile-devices", "Mobile Devices", "phone"},
    {"camera", "Cameras", "webcam"},
    {"network-wifi", "Wi-Fi", "wlan network internet"},
    {"network-ethernet", "Ethernet", "lan network internet ip dns"},
    {"network-vpn", "VPN", "network"},
    {"network-proxy", "Proxy", "network"},
    {"network-mobilehotspot", "Mobile Hotspot", "network wifi"},
    {"network-airplanemode", "Airplane Mode", "network"},
    {"network-advancedsettings", "Advanced Network Settings", "adapter internet"},
    {"personalization-background", "Background", "wallpaper desktop"},
    {"personalization-colors", "Colors", "dark mode light accent transparency"},
    {"themes", "Themes", "personalization"},
    {"lockscreen", "Lock Screen", "screensaver"},
    {"personalization-start", "Start", "menu"},
    {"taskbar", "Taskbar", "tray"},
    {"fonts", "Fonts", ""},
    {"personalization-lighting", "Dynamic Lighting", "rgb"},
    {"appsfeatures", "Installed Apps", "uninstall remove programs"},
    {"defaultapps", "Default Apps", "browser file type"},
    {"optionalfeatures", "Optional Features", "windows"},
    {"startupapps", "Startup Apps", "autostart boot"},
    {"videoplayback", "Video Playback", ""},
    {"yourinfo", "Your Info", "account picture"},
    {"signinoptions", "Sign-in Options", "password pin hello fingerprint"},
    {"emailandaccounts", "Email & Accounts", ""},
    {"otherusers", "Other Users", "account family"},
    {"backup", "Windows Backup Settings", "sync onedrive"},
    {"dateandtime", "Date & Time", "clock timezone"},
    {"regionlanguage", "Language & Region", "keyboard layout"},
    {"speech", "Speech", "voice"},
    {"gaming-gamebar", "Game Bar", "xbox"},
    {"gaming-gamedvr", "Captures", "game recording"},
    {"gaming-gamemode", "Game Mode", ""},
    {"easeofaccess-display", "Text Size", "accessibility"},
    {"easeofaccess-visualeffects", "Visual Effects", "accessibility animations scrollbars transparency"},
    {"easeofaccess-mousepointer", "Mouse Pointer", "accessibility cursor size"},
    {"easeofaccess-cursor", "Text Cursor", "accessibility caret"},
    {"easeofaccess-magnifier", "Magnifier Settings", "accessibility zoom"},
    {"easeofaccess-colorfilter", "Color Filters", "accessibility grayscale"},
    {"easeofaccess-highcontrast", "Contrast Themes", "accessibility"},
    {"easeofaccess-narrator", "Narrator Settings", "accessibility"},
    {"easeofaccess-audio", "Mono Audio", "accessibility"},
    {"easeofaccess-keyboard", "Accessibility Keyboard", "sticky filter toggle keys"},
    {"search", "Search Settings", "indexing"},
    {"privacy-general", "Privacy", "advertising"},
    {"privacy-location", "Location", "privacy gps"},
    {"privacy-webcam", "Camera Privacy", "webcam"},
    {"privacy-microphone", "Microphone Privacy", ""},
    {"privacy-feedback", "Diagnostics & Feedback", "privacy telemetry"},
    {"privacy-activityhistory", "Activity History", "privacy"},
    {"windowsdefender", "Windows Security Settings", "defender antivirus"},
    {"deviceencryption", "Device Encryption", "bitlocker"},
    {"findmydevice", "Find My Device", ""},
    {"windowsupdate", "Windows Update", "updates"},
    {"windowsupdate-history", "Update History", "windows"},
    {"windowsupdate-options", "Advanced Update Options", "windows"},
    {"windowsupdate-optionalupdates", "Optional Updates", "windows driver"},
    {"developers", "For Developers", "developer mode sideload sudo"},
};

} // namespace

std::vector<Item> settingsPages() {
    std::vector<Item> items;
    items.reserve(std::size(pages));
    for (const Page& page : pages)
        items.push_back(
            {std::string("ms-settings:") + page.link, page.title, page.keywords, "", ItemKind::setting, false, "", {}});
    return items;
}

} // namespace launcher
