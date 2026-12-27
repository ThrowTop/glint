-- Which games the owner has, from the files Steam keeps on this PC. Nothing is asked from the web, and only read.

local ffi = require("ffi")
ffi.cdef [[
    long RegGetValueA(void* key, const char* path, const char* name, uint32_t flags, uint32_t* type, void* data, uint32_t* size);
]]
local registry = ffi.load("advapi32")
local currentUser = ffi.cast("void*", ffi.cast("intptr_t", ffi.cast("int32_t", 0x80000001)))

local M = {}

function M.steamFolder()
    local data, size = ffi.new("char[1024]"), ffi.new("uint32_t[1]", 1024)
    if registry.RegGetValueA(currentUser, "Software\\Valve\\Steam", "SteamPath", 2, nil, data, size) ~= 0 then return nil end
    return (ffi.string(data):gsub("/", "\\"))
end

-- Who is signed in; while Steam is closed, who was last.
local function account(steam)
    local data, size = ffi.new("uint32_t[1]"), ffi.new("uint32_t[1]", 4)
    if registry.RegGetValueA(currentUser, "Software\\Valve\\Steam\\ActiveProcess", "ActiveUser", 16, nil, data, size) == 0
        and data[0] ~= 0 then return data[0] end
    local last, when = nil, -1
    for id, about in (glint.readFile(steam .. "\\config\\loginusers.vdf") or ""):gmatch('"(%d+)"%s*(%b{})') do
        local time = tonumber(about:match('"[Tt]imestamp"%s+"(%d+)"')) or 0
        -- The account is the lower half of the 64 bits.
        if time > when then
            local whole = 0ULL
            for digit in id:gmatch("%d") do whole = whole * 10 + tonumber(digit) end
            last, when = tonumber(whole % 4294967296ULL), time
        end
    end
    return last
end

-- The numbers Steam mixes its list of licenses with, the same ones for the same account (ran1 of Numerical Recipes).
local function numbers(seed)
    local floor, state, last, table_ = math.floor, seed, 0, {}
    local function step()
        local k = floor(state / 127773)
        state = 16807 * (state - k * 127773) - 2836 * k
        if state < 0 then state = state + 2147483647 end
    end
    for i = 39, 0, -1 do
        step()
        if i < 32 then table_[i] = state end
    end
    last = table_[0]
    local most = 0x7fffffff - 0x80000000 % 95
    return function()
        repeat
            step()
            local i = floor(last / 67108864)
            last = table_[i]
            table_[i] = state
        until last <= most
        return 32 + last % 95
    end
end

-- The fields of a protobuf message, one after the other.
local function fields(data)
    local at = 1
    local function number()
        local value, scale = 0, 1
        repeat
            local byte = data:byte(at)
            at, value, scale = at + 1, value + byte % 128 * scale, scale * 128
        until byte < 128
        return value
    end
    return function()
        if at > #data then return nil end
        local tag = number()
        local kind = tag % 8
        if kind == 0 then return (tag - kind) / 8, number() end
        local size = kind == 2 and number() or kind == 5 and 4 or kind == 1 and 8 or error("not a license")
        at = at + size
        return (tag - kind) / 8, data:sub(at - size, at - 1)
    end
end

-- The packages of the account, with "Owned" or "Family".
local function packages(steam, id)
    local data = assert(glint.readFile(steam .. "\\userdata\\" .. id .. "\\config\\licensecache"))
    local next_, plain = numbers(id), {}
    for i = 1, #data - 4 do plain[i] = string.char(bit.bxor(data:byte(i), next_())) end
    local all = {}
    -- What follows the list is its checksum.
    for field, license in fields(table.concat(plain)) do
        if field == 2 then
            local package, flags, owner = 0, 0, id
            for name, value in fields(license) do
                if name == 1 then package = value elseif name == 7 then flags = value elseif name == 12 then owner = value end
            end
            -- Pending, expired or taken back.
            if bit.band(flags, 4 + 8 + 32 + 1024) == 0 and all[package] ~= "Owned" then
                all[package] = owner == id and "Owned" or "Family"
            end
        end
    end
    return all
end

-- What is in the packages: Steam's packageinfo.vdf, a tree of names and values in binary.
local function games(steam, owned)
    local data = assert(glint.readFile(steam .. "\\appcache\\packageinfo.vdf"))
    local function number(at)
        local a, b, c, d = data:byte(at, at + 3)
        return a + b * 256 + c * 65536 + d * 16777216
    end
    local version, all = number(1), {}
    assert(version == 0x06565527 or version == 0x06565528, "another packageinfo.vdf")
    local function read(at, how, within)
        while true do
            local kind = data:byte(at)
            if kind == 8 then return at + 1 end
            local stop = assert(data:find("\0", at + 1, true))
            local name = data:sub(at + 1, stop - 1)
            at = stop + 1
            if kind == 0 then at = read(at, how, name)
            elseif kind == 1 then at = assert(data:find("\0", at, true)) + 1
            elseif kind == 2 then
                if how and within == "appids" and all[number(at)] ~= "Owned" then all[number(at)] = how end
                at = at + 4
            elseif kind == 7 then at = at + 8
            else error("another packageinfo.vdf") end
        end
    end
    local at = 9
    while number(at) ~= 0xffffffff do
        at = read(at + (version == 0x06565528 and 36 or 28), owned[number(at)], "")
    end
    return all
end

local known, stamp

-- "Owned" or "Family" by the number of a game. Empty when Steam's files are not as they were when this was written.
function M.owned(steam)
    local id = account(steam)
    if not id then return {} end
    local licenses = glint.info(steam .. "\\userdata\\" .. id .. "\\config\\licensecache")
    local contents = glint.info(steam .. "\\appcache\\packageinfo.vdf")
    if not licenses or not contents then return {} end
    local now = id .. " " .. licenses.time .. " " .. contents.time
    if now ~= stamp then
        local good, all = pcall(function() return games(steam, packages(steam, id)) end)
        known, stamp = good and all or {}, now
    end
    return known
end

return M
