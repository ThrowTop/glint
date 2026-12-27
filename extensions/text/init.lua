-- Make passwords and IDs, or change a text: "gen", "tx words".
--
-- "gen" makes identifiers, passwords and times, "gen 10" also a number from 1 to 10, "gen 5-20" one between these. "tx words" changes a text: base64, web address, hash, letters.

local ffi = require("ffi")
local bit = require("bit")
ffi.cdef [[
    int BCryptGenRandom(void* algorithm, unsigned char* into, unsigned size, unsigned flags);
    int BCryptHash(void* algorithm, const unsigned char* secret, unsigned secretSize, const char* text, unsigned size,
        unsigned char* into, unsigned room);
]]
local crypt = ffi.load("bcrypt")

local function random(count)
    local bytes = ffi.new("unsigned char[?]", count)
    assert(crypt.BCryptGenRandom(nil, bytes, count, 2) == 0)
    return bytes
end

local function hex(bytes, count)
    local out = {}
    for i = 0, count - 1 do out[#out + 1] = ("%02x"):format(bytes[i]) end
    return table.concat(out)
end

local function uuid()
    local b = random(16)
    b[6] = bit.bor(bit.band(b[6], 0x0F), 0x40)
    b[8] = bit.bor(bit.band(b[8], 0x3F), 0x80)
    return (hex(b, 16):gsub("^(%x%x%x%x%x%x%x%x)(%x%x%x%x)(%x%x%x%x)(%x%x%x%x)", "%1-%2-%3-%4-"))
end

local function password(length, letters)
    local out = {}
    -- Bytes past the last whole round would make some letters likelier.
    local limit = 256 - 256 % #letters
    while #out < length do
        local byte = random(1)[0]
        if byte < limit then
            local at = byte % #letters + 1
            out[#out + 1] = letters:sub(at, at)
        end
    end
    return table.concat(out)
end

local function hash(id, text, size)
    local into = ffi.new("unsigned char[?]", size)
    if crypt.BCryptHash(ffi.cast("void*", id), nil, 0, text, #text, into, size) ~= 0 then return end
    return hex(into, size)
end

local alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
local function encode64(text)
    return ((text:gsub(".", function(c)
        local bits, byte = "", c:byte()
        for i = 7, 0, -1 do bits = bits .. bit.band(bit.rshift(byte, i), 1) end
        return bits
    end) .. "0000"):gsub("%d%d%d?%d?%d?%d?", function(six)
        if #six < 6 then return "" end
        local at = tonumber(six, 2) + 1
        return alphabet:sub(at, at)
    end) .. ({ "", "==", "=" })[#text % 3 + 1])
end
local function decode64(text)
    if #text < 4 or #text % 4 ~= 0 or not text:match("^[%w+/]+=?=?$") then return end
    local out = text:gsub("=", ""):gsub(".", function(c)
        local bits, value = "", alphabet:find(c, 1, true) - 1
        for i = 5, 0, -1 do bits = bits .. bit.band(bit.rshift(value, i), 1) end
        return bits
    end):gsub("%d%d%d?%d?%d?%d?%d?%d?", function(eight)
        return #eight == 8 and string.char(tonumber(eight, 2)) or ""
    end)
    return not out:find("[%z\1-\8\14-\31]") and out or nil
end

local function row(text, what, symbol)
    return { title = text, subtitle = what, symbol = symbol or "textformat", actionTitle = "Copy",
        action = function() glint.copy(text) end }
end

-- Each as likely as the others.
local function between(from, to)
    local count = to - from + 1
    local limit = 2 ^ 48 - 2 ^ 48 % count
    while true do
        local bytes, value = random(6), 0
        for i = 0, 5 do value = value * 256 + bytes[i] end
        if value < limit then return ("%d"):format(from + value % count) end
    end
end

glint.command("gen", { title = "Generate", subtitle = "Random number, password, UUID, time", symbol = "wand.and.stars", words = "uuid password random number roll dice" },
    function(query)
        local from, to = query:match("^%s*(%d+)%s*[-%s]%s*(%d+)%s*$")
        if not from then from, to = 1, query:match("^%s*(%d+)%s*$") end
        from, to = tonumber(from), tonumber(to)
        local number = to and from <= to and to < 1e12 and row(between(from, to), ("From %d to %d; Ctrl+Enter for another"):format(from, to), "dice")
        local length = math.max(4, math.min(tonumber(query:match("%d+")) or 20, 128))
        local letters = "abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789"
        local rows = {
            row(uuid(), "UUID", "number"),
            row(password(length, letters .. "!#$%&*+-=?@_"), length .. " letters, digits and signs; a number changes that", "key"),
            row(password(length, letters), length .. " letters and digits", "key"),
            row(hex(random(16), 16), "16 random bytes", "number"),
            row(tostring(os.time()), "Seconds since 1970", "clock"),
            row(os.date("!%Y-%m-%dT%H:%M:%SZ"), "Now, ISO 8601", "clock"),
            row(os.date("%Y-%m-%d"), "Today", "calendar"),
        }
        if number then table.insert(rows, 1, number) end
        return rows
    end)

glint.command("tx", { title = "Change Text", subtitle = "Base64, hash, letters; takes the clipboard", symbol = "textformat",
    words = "encode decode base64 hash sha uppercase" }, function(query)
        local text = query ~= "" and query or glint.clipboard()
        if text == "" or #text > 100000 then return end
        local rows = {}
        local decoded = decode64(text)
        if decoded then rows[#rows + 1] = row(decoded, "From Base64") end
        if text:find("%%%x%x") then
            rows[#rows + 1] = row(text:gsub("+", " "):gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end),
                "From a web address")
        end
        local pretty = glint.decode(text)
        if type(pretty) == "table" then rows[#rows + 1] = row(glint.encode(pretty), "JSON on one line", "curlybraces") end
        rows[#rows + 1] = row(text:upper(), "Capitals")
        rows[#rows + 1] = row(text:lower(), "Small letters")
        rows[#rows + 1] = row(encode64(text), "To Base64")
        rows[#rows + 1] = row(text:gsub("[^%w%-._~]", function(c) return ("%%%02X"):format(c:byte()) end), "For a web address")
        rows[#rows + 1] = row(hash(0x41, text, 32), "SHA-256", "number")
        rows[#rows + 1] = row(hash(0x31, text, 20), "SHA-1", "number")
        rows[#rows + 1] = row(hash(0x21, text, 16), "MD5", "number")
        local _, words = text:gsub("%S+", "")
        rows[#rows + 1] = row(tostring(#text), ("bytes, %d words"):format(words), "ruler")
        return rows
    end)
