-- "screen" changes the resolution and the refresh rate of the main monitor; also dark mode.
-- "bright 40" sets how bright the monitors are, "bright" shows each.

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

ffi.cdef [[
typedef struct { void* handle; uint16_t name[128]; } launcher_monitor;
typedef int (__stdcall *launcher_each)(void* monitor, void* dc, void* rect, intptr_t data);
int EnumDisplayMonitors(void* dc, const void* clip, launcher_each each, intptr_t data);
int GetNumberOfPhysicalMonitorsFromHMONITOR(void* monitor, uint32_t* count);
int GetPhysicalMonitorsFromHMONITOR(void* monitor, uint32_t count, launcher_monitor* all);
int DestroyPhysicalMonitors(uint32_t count, launcher_monitor* all);
int GetMonitorBrightness(void* monitor, uint32_t* least, uint32_t* now, uint32_t* most);
int SetMonitorBrightness(void* monitor, uint32_t to);
]]

-- Over the monitor's cable (DDC/CI), which takes about 50 ms for each question. Some monitors have it switched off.
local function eachMonitor(work)
    local dxva, screens = ffi.load("dxva2"), {}
    local each = ffi.cast("launcher_each", function(monitor)
        screens[#screens + 1] = monitor
        return 1
    end)
    user32.EnumDisplayMonitors(nil, nil, each, 0)
    each:free()
    local number = 0
    for _, screen in ipairs(screens) do
        local count = ffi.new("uint32_t[1]")
        if dxva.GetNumberOfPhysicalMonitorsFromHMONITOR(screen, count) ~= 0 and count[0] > 0 then
            local all = ffi.new("launcher_monitor[?]", count[0])
            if dxva.GetPhysicalMonitorsFromHMONITOR(screen, count[0], all) ~= 0 then
                for i = 0, count[0] - 1 do
                    number = number + 1
                    work(number, all[i].handle, dxva)
                end
                dxva.DestroyPhysicalMonitors(count[0], all)
            end
        end
    end
end
jit.off(eachMonitor) -- Windows calls back into Lua

local levels, read = {}, 0
local function readLevels()
    if os.time() - read < 10 then return end
    levels, read = {}, os.time()
    eachMonitor(function(number, handle, dxva)
        local least, now, most = ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]")
        if dxva.GetMonitorBrightness(handle, least, now, most) ~= 0 and most[0] > least[0] then
            levels[number] = math.floor((now[0] - least[0]) / (most[0] - least[0]) * 100 + 0.5)
        else
            levels[number] = false
        end
    end)
end

-- Of one monitor, or of all without a number.
local function brighten(only, change)
    return function()
        readLevels()
        eachMonitor(function(number, handle, dxva)
            if levels[number] and (not only or number == only) then
                local least, now, most = ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]")
                if dxva.GetMonitorBrightness(handle, least, now, most) ~= 0 then
                    levels[number] = math.max(0, math.min(100, change(levels[number])))
                    dxva.SetMonitorBrightness(handle, math.floor(least[0] + (most[0] - least[0]) * levels[number] / 100 + 0.5))
                end
            end
        end)
        read = os.time()
    end
end

launcher.command("bright", { title = "Brightness", subtitle = "Of the monitors", symbol = "sun.max", words = "monitor dim display light" },
    function(query)
        readLevels()
        local wanted = tonumber(query:match("^%s*(%d+)%s*$"))
        local rows = {}
        if wanted then
            wanted = math.min(wanted, 100)
            rows[1] = { title = ("Set to %d%%"):format(wanted), subtitle = "All monitors", symbol = "sun.max",
                action = brighten(nil, function() return wanted end) }
        end
        for number, level in ipairs(levels) do
            local function to(title, symbol, change, shortcut)
                return { title = title, symbol = symbol, shortcut = shortcut, keepOpen = true, action = brighten(number, change) }
            end
            rows[#rows + 1] = not level and { title = "Monitor " .. number, subtitle = "Does not take it over its cable (DDC/CI)", symbol = "display" }
                or { title = "Monitor " .. number, subtitle = level .. "%", progress = level / 100, symbol = "display", actions = {
                    wanted and to(("Set to %d%%"):format(wanted), "sun.max", function() return wanted end)
                        or to(level > 50 and "Dim to 20%" or "Full Brightness", "sun.max", function() return level > 50 and 20 or 100 end),
                    to("Brighter", "plus", function(now) return now + 10 end, "ctrl+up"),
                    to("Darker", "minus", function(now) return now - 10 end, "ctrl+down") } }
        end
        if #rows == 0 then rows[1] = { title = "No monitor answers", symbol = "display" } end
        return rows
    end)
