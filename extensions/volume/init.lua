-- "vol 30" sets the volume, "vol" also lists where sound comes out and goes in: Enter switches to one.
-- "mix" sets the volume of single programs: "mix discord 30".

local ffi = require("ffi")
ffi.cdef [[
    typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } launcher_guid;
    typedef struct { launcher_guid set; uint32_t id; } launcher_key;
    typedef struct { uint16_t kind, r1, r2, r3; wchar_t* text; void* more; } launcher_value;
    typedef struct { void** functions; } launcher_object;
    long CoCreateInstance(const launcher_guid* class, void* outer, uint32_t context, const launcher_guid* id, void** object);
    void CoTaskMemFree(void* memory);
    long PropVariantClear(void* value);
    int WideCharToMultiByte(unsigned page, uint32_t flags, const wchar_t* from, int count, char* to, int size, void*, void*);
]]
local ole = ffi.load("ole32")

local function guid(text)
    local a, b, c, d, e = text:match("(%x+)-(%x+)-(%x+)-(%x+)-(%x+)")
    local rest = {}
    for pair in (d .. e):gmatch("%x%x") do rest[#rest + 1] = tonumber(pair, 16) end
    return ffi.new("launcher_guid", tonumber(a, 16), tonumber(b, 16), tonumber(c, 16), rest)
end

local enumeratorClass, enumeratorId =
    guid("BCDE0395-E52F-467C-8E3D-C4579291692E"), guid("A95664D2-9614-4F35-A746-DE8DB63617E6")
-- Not documented, but what every program that switches the output uses.
local policyClass, policyId = guid("870AF99C-171D-4F9E-AF0D-E63DF40C2BC9"), guid("F8679F50-850A-41CF-9C72-430F290290C8")
local volumeId = guid("5CDF2C82-841E-4546-9722-0CF74078229A")
local nameKey = ffi.new("launcher_key", guid("A45C254E-DF1C-4EFD-8020-67D146A850E0"), 14)

-- Calls a COM object's function by its place. Objects are released when Lua collects them.
local function call(object, place, types, ...)
    return ffi.cast("long(*)(void*" .. types .. ")", object.functions[place])(object, ...)
end
local function owned(out)
    if out[0] == nil then return end
    return ffi.gc(ffi.cast("launcher_object*", out[0]), function(object) call(object, 2, "") end)
end
local function made(class, id)
    local out = ffi.new("void*[1]")
    ole.CoCreateInstance(class, nil, 23, id, out)
    return owned(out)
end

local function utf8(wide)
    local size = ffi.C.WideCharToMultiByte(65001, 0, wide, -1, nil, 0, nil, nil)
    local text = ffi.new("char[?]", size)
    ffi.C.WideCharToMultiByte(65001, 0, wide, -1, text, size, nil, nil)
    return ffi.string(text)
end

-- Its name for people and its id, once as text and once as Windows wants it.
local function describe(device)
    local id, store, value = ffi.new("wchar_t*[1]"), ffi.new("void*[1]"), ffi.new("launcher_value")
    call(device, 5, ", wchar_t**", id)
    call(device, 4, ", uint32_t, void**", 0, store)
    store = owned(store)
    local name = "Unknown device"
    if store and call(store, 5, ", const launcher_key*, launcher_value*", nameKey, value) == 0 and value.kind == 31 then
        name = utf8(value.text)
    end
    ole.PropVariantClear(value)
    return { name = name, id = utf8(id[0]), wide = ffi.gc(id[0], ole.CoTaskMemFree) }
end

-- flow: 0 for sound that comes out, 1 for microphones.
local function standard(all, flow)
    local out = ffi.new("void*[1]")
    call(all, 4, ", int, int, void**", flow, 0, out)
    return owned(out)
end
local function devices(all, flow)
    local out, count, list = ffi.new("void*[1]"), ffi.new("uint32_t[1]"), {}
    call(all, 3, ", int, uint32_t, void**", flow, 1, out)
    local found = owned(out)
    if not found then return list end
    call(found, 3, ", uint32_t*", count)
    for i = 0, count[0] - 1 do
        local one = ffi.new("void*[1]")
        call(found, 4, ", uint32_t, void**", i, one)
        list[#list + 1] = describe(owned(one))
    end
    return list
end

local Volume = {}
Volume.__index = Volume
local function volumeOf(flow)
    local device = standard(made(enumeratorClass, enumeratorId), flow)
    if not device then return end
    local out = ffi.new("void*[1]")
    call(device, 3, ", const launcher_guid*, uint32_t, void*, void**", volumeId, 23, nil, out)
    local object = owned(out)
    return object and setmetatable({ object = object, device = device }, Volume)
end
function Volume:level()
    local level = ffi.new("float[1]")
    call(self.object, 9, ", float*", level)
    return math.floor(level[0] * 100 + 0.5)
end
function Volume:set(level)
    call(self.object, 7, ", float, void*", math.max(0, math.min(100, level)) / 100, nil)
end
function Volume:muted()
    local muted = ffi.new("int[1]")
    call(self.object, 15, ", int*", muted)
    return muted[0] ~= 0
end
function Volume:mute(on) call(self.object, 14, ", int, void*", on and 1 or 0, nil) end

local function switchTo(device)
    local policy = made(policyClass, policyId)
    -- For programs, for media and for calls.
    for role = 0, 2 do call(policy, 13, ", const wchar_t*, int", device.wide, role) end
end

local function step(by)
    return function()
        local volume = volumeOf(0)
        volume:mute(false)
        volume:set(volume:level() + by)
    end
end
local function toggleMute(flow)
    return function()
        local volume = volumeOf(flow)
        if volume then volume:mute(not volume:muted()) end
    end
end

local about = { title = "Volume", subtitle = "And where sound comes out", symbol = "speaker.wave.2",
    words = "sound audio output device microphone speakers headphones" }
launcher.command("vol", about, function(query)
    local out = volumeOf(0)
    if not out then return { { title = "There is no sound device", symbol = "speaker.slash" } } end
    local wanted = tonumber(query:match("^%d+$"))
    if wanted and wanted <= 100 then
        return { { title = ("Set to %d%%"):format(wanted), subtitle = ("Now %d%%"):format(out:level()),
            symbol = "speaker.wave.2", action = function()
                local volume = volumeOf(0)
                volume:mute(false)
                volume:set(wanted)
            end } }
    end
    local muted = out:muted()
    local rows = { {
        title = muted and "Muted" or out:level() .. "%", subtitle = "Enter mutes, or type a number",
        symbol = muted and "speaker.slash" or "speaker.wave.2", progress = out:level() / 100,
        actions = {
            { title = muted and "Unmute" or "Mute", symbol = "speaker.slash", keepOpen = true, action = toggleMute(0) },
            { title = "Louder", symbol = "plus", shortcut = "ctrl+up", keepOpen = true, action = step(5) },
            { title = "Quieter", symbol = "minus", shortcut = "ctrl+down", keepOpen = true, action = step(-5) },
        },
    } }
    local all = made(enumeratorClass, enumeratorId)
    for flow = 0, 1 do
        local now = standard(all, flow)
        now = now and describe(now).id
        for _, device in ipairs(devices(all, flow)) do
            local used = device.id == now
            rows[#rows + 1] = { title = device.name, symbol = flow == 0 and "speaker.wave.2" or "mic",
                subtitle = flow == 0 and "Sound comes out here" or "Microphone",
                accessory = used and "In use" or nil, actions = {
                    { title = "Switch to It", symbol = "checkmark", keepOpen = true, action = function() switchTo(device) end },
                } }
        end
    end
    if query == "" then return rows end
    local found = {}
    for _, row in ipairs(rows) do
        if row.title:lower():find(query:lower(), 1, true) then found[#found + 1] = row end
    end
    return found
end)

local managerId, controlId, simpleId = guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"),
    guid("BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D"), guid("87CE5498-68D6-44E5-9215-6DA47EF883D8")
local function as(object, id)
    local out = ffi.new("void*[1]")
    call(object, 0, ", const launcher_guid*, void**", id, out)
    return owned(out)
end

-- The programs that can make sound now, each with all its streams: { name, path, streams, level, muted }.
local function programs()
    local device = standard(made(enumeratorClass, enumeratorId), 0)
    if not device then return {} end
    local out, count = ffi.new("void*[1]"), ffi.new("int[1]")
    call(device, 3, ", const launcher_guid*, uint32_t, void*, void**", managerId, 23, nil, out)
    local manager = owned(out)
    if not manager then return {} end
    out = ffi.new("void*[1]")
    call(manager, 5, ", void**", out)
    local sessions = owned(out)
    if not sessions then return {} end
    call(sessions, 3, ", int*", count)
    local running, found, list = {}, {}, {}
    for _, process in ipairs(launcher.processes()) do running[process.id] = process end
    for i = 0, count[0] - 1 do
        out = ffi.new("void*[1]")
        call(sessions, 4, ", int, void**", i, out)
        local session = owned(out)
        local control, stream = session and as(session, controlId), session and as(session, simpleId)
        if control and stream then
            local id = ffi.new("uint32_t[1]")
            call(control, 14, ", uint32_t*", id)
            local process = running[id[0]]
            local own = call(control, 15, "") == 0
            local name = own and "System Sounds" or process and process.name:gsub("%.[eE][xX][eE]$", "")
            if name then
                local program = found[name]
                if not program then
                    local level, muted = ffi.new("float[1]"), ffi.new("int[1]")
                    call(stream, 4, ", float*", level)
                    call(stream, 6, ", int*", muted)
                    program = { name = name, path = not own and process.path or nil, streams = {}, level = math.floor(level[0] * 100 + 0.5),
                        muted = muted[0] ~= 0 }
                    found[name] = program
                    list[#list + 1] = program
                end
                table.insert(program.streams, stream)
            end
        end
    end
    table.sort(list, function(a, b) return a.name:lower() < b.name:lower() end)
    return list
end

local function setProgram(name, change)
    return function()
        for _, program in ipairs(programs()) do
            if program.name == name then
                local level, muted = change(program)
                for _, stream in ipairs(program.streams) do
                    call(stream, 3, ", float, void*", math.max(0, math.min(100, level)) / 100, nil)
                    call(stream, 5, ", int, void*", muted and 1 or 0, nil)
                end
            end
        end
    end
end

launcher.command("mix", { title = "Volume of Programs", subtitle = "Each one by itself", symbol = "slider.horizontal.3",
    words = "mixer sound audio mute app" }, function(query)
    local name, wanted = query:lower():match("^(.-)%s*(%d*)%s*$")
    wanted = tonumber(wanted)
    if wanted and wanted > 100 then wanted = 100 end
    local rows = {}
    for _, program in ipairs(programs()) do
        if program.name:lower():find(name, 1, true) then
            local by = function(step) return setProgram(program.name, function(now) return now.level + step, false end) end
            local mute = { title = program.muted and "Unmute" or "Mute", symbol = "speaker.slash", keepOpen = true,
                action = setProgram(program.name, function(now) return now.level, not now.muted end) }
            local row = { title = program.name, iconOf = program.path, symbol = not program.path and "speaker.wave.2" or nil,
                subtitle = program.muted and "Muted" or program.level .. "%", progress = program.muted and 0 or program.level / 100,
                actions = { mute,
                    { title = "Louder", symbol = "plus", shortcut = "ctrl+up", keepOpen = true, action = by(5) },
                    { title = "Quieter", symbol = "minus", shortcut = "ctrl+down", keepOpen = true, action = by(-5) } } }
            if wanted then
                row.accessory = "to " .. wanted .. "%"
                table.insert(row.actions, 1, { title = ("Set to %d%%"):format(wanted), symbol = "speaker.wave.2",
                    action = setProgram(program.name, function() return wanted, false end) })
            end
            rows[#rows + 1] = row
        end
    end
    if #rows == 0 then rows[1] = { title = "No program makes sound now", symbol = "speaker.slash" } end
    return rows
end)

launcher.item { title = "Mute or Unmute Microphone", subtitle = "Sound", symbol = "mic.slash", words = "mic mute input",
    action = function()
        toggleMute(1)()
        local volume = volumeOf(1)
        if volume then launcher.notify(volume:muted() and "Microphone muted" or "Microphone on", describe(volume.device).name) end
    end }
