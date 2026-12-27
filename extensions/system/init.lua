-- Lock, sleep, restart and other things to do with the PC.
--
-- Things to do with the PC, found by their name.

local function run(program, arguments)
    return function() glint.run(program, arguments or "", true) end
end

local ffi = require("ffi")
ffi.cdef [[
    int LockWorkStation(void);
    int SendMessageTimeoutW(void* window, unsigned message, uintptr_t first, intptr_t second, unsigned flags,
        unsigned milliseconds, uintptr_t* result);
    void keybd_event(unsigned char key, unsigned char scan, unsigned flags, uintptr_t extra);
    int SetSuspendState(unsigned char hibernate, unsigned char force, unsigned char noWake);
]]
local user = ffi.load("user32")

local function key(code)
    return function()
        user.keybd_event(code, 0, 0, 0)
        user.keybd_event(code, 0, 2, 0)
    end
end

local risky = { ["Restart"] = true, ["Restart to Firmware"] = true, ["Shut Down"] = true, ["Sign Out"] = true,
    ["Empty Recycle Bin"] = true, ["Restart Explorer"] = true }

local function item(title, symbol, words, action, subtitle)
    glint.item { title = title, symbol = symbol, words = words, action = action, subtitle = subtitle or "System",
        confirm = risky[title] }
end

item("Glint Settings", "gearshape", "launcher preferences options config", glint.openSettings, "Glint")
item("Restart Glint", "arrow.clockwise", "reload launcher path environment variables", glint.restart, "Also reads PATH and other variables anew")
item("Lock", "lock", "lock screen", function() user.LockWorkStation() end)
item("Sleep", "moon", "standby suspend", function() ffi.load("powrprof").SetSuspendState(0, 0, 0) end)
item("Restart", "restart", "reboot", run("shutdown", "/r /t 0"))
item("Restart to Firmware", "cpu", "bios uefi", run("shutdown", "/r /fw /t 0"), "Opens the UEFI settings of the mainboard")
item("Shut Down", "power", "turn off power", run("shutdown", "/s /t 0"))
item("Sign Out", "person", "log out off", run("shutdown", "/l"))
item("Turn Off Displays", "display", "screen monitor black", function()
    glint.wait(0.5) -- the key that chose this would switch them on again
    user.SendMessageTimeoutW(ffi.cast("void*", 0xFFFF), 0x112, 0xF170, 2, 2, 1000, nil)
end)
item("Empty Recycle Bin", "trash", "trash delete", function()
    -- Not here, because it can take long and the other extensions would wait.
    glint.execute { program = "powershell", arguments = { "-NoProfile", "-Command", "Clear-RecycleBin -Force" } }
end)
item("Open Recycle Bin", "trash", "trash", function() glint.open("shell:RecycleBinFolder") end)
item("Restart Explorer", "arrow.clockwise", "taskbar desktop", function()
    for _, process in ipairs(glint.processes()) do
        if process.name:lower() == "explorer.exe" then
            glint.endProcess(process.id, process.name)
        end
    end
    glint.wait(1)
    -- Windows usually starts it again itself.
    for _, process in ipairs(glint.processes()) do
        if process.name:lower() == "explorer.exe" then return end
    end
    glint.run("explorer.exe")
end)
item("Restart Graphics Driver", "display", "gpu reset win ctrl shift b", function()
    for _, code in ipairs { 0x5B, 0x11, 0x10, 0x42 } do user.keybd_event(code, 0, 0, 0) end
    for _, code in ipairs { 0x42, 0x10, 0x11, 0x5B } do user.keybd_event(code, 0, 2, 0) end
end, "The screen is black for a moment")
item("Play or Pause", "play", "music media", key(0xB3), "Media")
item("Next Track", "music.note", "music media skip", key(0xB0), "Media")
item("Previous Track", "music.note", "music media back", key(0xB1), "Media")
item("Flush DNS", "network", "ipconfig cache", run("ipconfig", "/flushdns"))

ffi.cdef "uint32_t SetThreadExecutionState(uint32_t state);"
glint.command("awake", { title = "Keep Awake", subtitle = "The PC and its screens, until it is stopped", symbol = "cup.and.saucer",
    words = "caffeine sleep insomnia screen on" }, function(query)
    local count, unit = query:match("^%s*([%d.]+)%s*([hm]?)")
    local minutes = tonumber(count) and tonumber(count) * (unit == "h" and 60 or 1)
    local for_ = minutes and (minutes >= 60 and ("%g h"):format(math.floor(minutes / 6 + 0.5) / 10) or ("%g min"):format(minutes))
    return { { title = "Keep Awake" .. (for_ and " for " .. for_ or ""), subtitle = for_ and "Stopping the activity ends it sooner" or "Until the activity is stopped; \"awake 2h\" for a time",
        symbol = "cup.and.saucer", action = function()
            local ends = minutes and os.time() + minutes * 60
            glint.activity { title = "Keep awake", text = ends and "Until " .. os.date("%H:%M", ends) or "Enter stops it" }
            repeat
                -- Counts as if a key was pressed just now: ES_SYSTEM_REQUIRED and ES_DISPLAY_REQUIRED.
                ffi.C.SetThreadExecutionState(3)
                glint.wait(ends and math.max(0, math.min(50, ends - os.time())) or 50)
            until ends and os.time() >= ends
            glint.activity { gone = true }
        end } }
end)
