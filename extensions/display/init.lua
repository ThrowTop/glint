-- "screen" changes the resolution and the refresh rate of the main monitor; also dark mode, and turning the screen off.

local ffi = require("ffi")
ffi.cdef [[
typedef struct {
    uint16_t name[32]; uint16_t version, driver, size, extra; uint32_t fields;
    int32_t x, y; uint32_t orientation, fixed; int16_t color, duplex, resolution, tt, collate;
    uint16_t form[32]; uint16_t pixels; uint32_t bits, width, height, flags, frequency;
    uint32_t icm, intent, media, dither, r1, r2, pw, ph;
} launcher_mode;
int EnumDisplaySettingsW(const wchar_t* device, uint32_t number, launcher_mode* mode);
long ChangeDisplaySettingsW(launcher_mode* mode, uint32_t flags);
intptr_t SendMessageTimeoutW(void* window, unsigned message, uintptr_t w, const wchar_t* l, unsigned flags, unsigned ms, uintptr_t* result);
int PostMessageW(void* window, unsigned message, uintptr_t w, intptr_t l);
void* GetDesktopWindow(void);
void* FindWindowW(const wchar_t* class_, const wchar_t* title);
]]
local user32 = ffi.load("user32")

local function mode(number)
    local value = ffi.new("launcher_mode")
    value.size = ffi.sizeof(value)
    return user32.EnumDisplaySettingsW(nil, number, value) ~= 0 and value or nil
end

local function use(wanted)
    -- DM_PELSWIDTH, DM_PELSHEIGHT and DM_DISPLAYFREQUENCY; kept for the next start.
    wanted.fields = 0x80000 + 0x100000 + 0x400000
    if user32.ChangeDisplaySettingsW(wanted, 2) ~= 0 then -- CDS_TEST
        launcher.notify("The monitor does not take this")
        return
    end
    user32.ChangeDisplaySettingsW(wanted, 1)
end

launcher.command("screen", { title = "Resolution and Refresh Rate", subtitle = "Of the main monitor", symbol = "display",
    words = "monitor hz display resolution" }, function(query)
    local now = mode(0xFFFFFFFF) -- the one in use
    local seen, all = {}, {}
    local number = 0
    while true do
        local each = mode(number)
        if not each then break end
        number = number + 1
        local key = ("%d × %d   %d Hz"):format(each.width, each.height, each.frequency)
        if each.bits == 32 and not seen[key] and (key:gsub("[^%w]", "")):lower():find((query:gsub("[^%w]", "")):lower(), 1, true) then
            seen[key] = true
            all[#all + 1] = { mode = each, key = key }
        end
    end
    table.sort(all, function(a, b)
        a, b = a.mode, b.mode
        if a.width * a.height ~= b.width * b.height then return a.width * a.height > b.width * b.height end
        return a.frequency > b.frequency
    end)
    local rows = {}
    for i = 1, math.min(#all, 100) do
        local each = all[i]
        local used = now and each.mode.width == now.width and each.mode.height == now.height and each.mode.frequency == now.frequency
        rows[i] = { title = each.key, symbol = used and "checkmark" or "display", accessory = used and "in use" or nil,
            actionTitle = "Use", action = not used and function() use(each.mode) end or nil }
    end
    return rows
end)

launcher.item { title = "Dark or Light Mode", subtitle = "For Windows and programs", symbol = "moon", words = "theme appearance",
    action = function()
        local key = "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"
        local result = launcher.execute { program = "reg", arguments = { "query", key, "/v", "AppsUseLightTheme" } }
        local to = result and result.output:find("0x1", 1, true) and "0" or "1"
        for _, name in ipairs { "AppsUseLightTheme", "SystemUsesLightTheme" } do
            launcher.execute { program = "reg", arguments = { "add", key, "/v", name, "/t", "REG_DWORD", "/d", to, "/f" } }
        end
        local words = ffi.new("wchar_t[20]")
        for i = 1, #"ImmersiveColorSet" do words[i - 1] = ("ImmersiveColorSet"):byte(i) end
        user32.SendMessageTimeoutW(ffi.cast("void*", 0xFFFF), 0x1A, 0, words, 2, 200, nil) -- WM_SETTINGCHANGE, to all
    end }

launcher.item { title = "Turn Off Screen", subtitle = "Until the mouse or a key is used", symbol = "display", words = "monitor sleep black",
    action = function()
        launcher.wait(0.6) -- the key that chose this would wake it
        user32.PostMessageW(user32.GetDesktopWindow(), 0x112, 0xF170, 2) -- WM_SYSCOMMAND, SC_MONITORPOWER
    end }
