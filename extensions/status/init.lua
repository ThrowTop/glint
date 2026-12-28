-- Show processor, memory, graphics card and disk use.
--
-- "stat" shows how busy the PC is: processor, memory, graphics card, disks and since when it runs.

local ffi = require("ffi")
ffi.cdef [[
    typedef struct { unsigned length, load; uint64_t total, free, pageTotal, pageFree, virtualTotal, virtualFree, extended; } status_memory;
    int GlobalMemoryStatusEx(status_memory* memory);
    int GetSystemTimes(uint64_t* idle, uint64_t* kernel, uint64_t* user);
    uint64_t GetTickCount64(void);
    int GetDiskFreeSpaceExA(const char* folder, uint64_t* available, uint64_t* total, uint64_t* free);
    unsigned GetLogicalDrives(void);
    unsigned GetDriveTypeA(const char* drive);
]]

local function times()
    local idle, kernel, user = ffi.new("uint64_t[1]"), ffi.new("uint64_t[1]"), ffi.new("uint64_t[1]")
    ffi.C.GetSystemTimes(idle, kernel, user)
    return tonumber(idle[0]), tonumber(kernel[0] + user[0]) -- the kernel's time has the idle one in it
end

-- "1 day, 10 hours, 48 minutes"
local function lasted(seconds)
    local parts = {}
    for _, each in ipairs { { "day", seconds / 86400 }, { "hour", seconds / 3600 % 24 }, { "minute", seconds / 60 % 60 } } do
        local count = math.floor(each[2])
        if count > 0 then parts[#parts + 1] = count .. " " .. each[1] .. (count == 1 and "" or "s") end
    end
    return #parts > 0 and table.concat(parts, ", ") or "Less than a minute"
end

glint.command("stat", { title = "System Status", subtitle = "Processor, memory, graphics card, disks", symbol = "gauge.with.dots.needle.50percent", words = "cpu ram gpu usage uptime" },
    function()
        local idle, all = times()
        local memory = ffi.new("status_memory", { length = ffi.sizeof("status_memory") })
        ffi.C.GlobalMemoryStatusEx(memory)
        local used = memory.total - memory.free
        local up = tonumber(ffi.C.GetTickCount64()) / 1000
        local rows = {
            { title = "Processor", subtitle = "…", symbol = "cpu", actions = { { title = "Task Manager", symbol = "chart.bar", action = function() glint.open("taskmgr.exe") end },
                { title = "What Uses It", symbol = "list.bullet", query = "kill " } } },
            { title = "Memory", subtitle = glint.size(tonumber(used)) .. " of " .. glint.size(tonumber(memory.total)), accessory = memory.load .. " %", progress = memory.load / 100, symbol = "memorychip", query = "kill " },
        }
        for i = 0, 25 do
            local drive = string.char(65 + i) .. ":\\"
            if math.floor(ffi.C.GetLogicalDrives() / 2 ^ i) % 2 == 1 and ffi.C.GetDriveTypeA(drive) == 3 then
                local free, total = ffi.new("uint64_t[1]"), ffi.new("uint64_t[1]")
                if ffi.C.GetDiskFreeSpaceExA(drive, nil, total, free) ~= 0 then
                    local share = 1 - tonumber(free[0]) / tonumber(total[0])
                    rows[#rows + 1] = { title = "Disk " .. drive:sub(1, 2), subtitle = glint.size(tonumber(free[0])) .. " free of " .. glint.size(tonumber(total[0])), accessory = ("%d %%"):format(share * 100),
                        progress = share, symbol = "internaldrive", actions = { { title = "Open", symbol = "folder", action = function() glint.open(drive) end },
                            { title = "What Takes Room", symbol = "list.bullet", query = "large " .. drive } } }
                end
            end
        end
        rows[#rows + 1] = { title = lasted(up), subtitle = "Since the last start", symbol = "clock" }
        glint.show(rows)
        local result = glint.execute { program = "nvidia-smi", arguments = { "--query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw", "--format=csv,noheader,nounits" } }
        local name, load, taken, total, heat, power = (result and result.output or ""):match("^([^,]+), (%d+), (%d+), (%d+), (%d+), ([%d.]+)")
        if name then
            table.insert(rows, 3, { title = name, subtitle = ("%.1f of %.1f GB, %d °C, %d W"):format(taken / 1024, total / 1024, heat, tonumber(power)), accessory = load .. " %", progress = load / 100, symbol = "display" })
        end
        glint.wait(0.3)
        local idleNow, allNow = times()
        local busy = allNow > all and 1 - (idleNow - idle) / (allNow - all) or 0
        rows[1].subtitle, rows[1].accessory, rows[1].progress = os.getenv("NUMBER_OF_PROCESSORS") .. " threads", ("%d %%"):format(busy * 100), busy
        return rows
    end)
