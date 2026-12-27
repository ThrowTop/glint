-- Makes a QR code of up to 271 bytes: versions 1 to 10, the lowest error correction, always the first mask.

local bit = require("bit")
local band, bxor, rshift, lshift = bit.band, bit.bxor, bit.rshift, bit.lshift

-- By version: data bytes, correction bytes in each block, blocks. The later blocks hold a byte more when it does not divide.
local versions = { { 19, 7, 1 }, { 34, 10, 1 }, { 55, 15, 1 }, { 80, 20, 1 }, { 108, 26, 1 }, { 136, 18, 2 }, { 156, 20, 2 },
    { 194, 24, 2 }, { 232, 30, 2 }, { 274, 18, 4 } }
local alignment = { {}, { 6, 18 }, { 6, 22 }, { 6, 26 }, { 6, 30 }, { 6, 34 }, { 6, 22, 38 }, { 6, 24, 42 }, { 6, 26, 46 },
    { 6, 28, 50 } }

local power, log = {}, {}
do
    local value = 1
    for i = 0, 254 do
        power[i], log[value] = value, i
        value = value * 2
        if value > 255 then value = bxor(value, 0x11D) end
    end
end
local function multiply(a, b) return (a == 0 or b == 0) and 0 or power[(log[a] + log[b]) % 255] end

local function correction(data, count)
    local generator = { 1 }
    for i = 0, count - 1 do
        local by = {}
        for j = 1, #generator + 1 do
            by[j] = bxor(generator[j] or 0, multiply(generator[j - 1] or 0, power[i]))
        end
        generator = by
    end
    local rest = {}
    for i = 1, count do rest[i] = 0 end
    for _, byte in ipairs(data) do
        local factor = bxor(byte, rest[1])
        for i = 1, count do rest[i] = bxor(rest[i + 1] or 0, multiply(generator[i + 1], factor)) end
    end
    return rest
end

-- What follows a number of some bits so its remainder is 0.
local function remainder(value, bits, generator)
    local rest = lshift(value, bits)
    for i = 31, bits, -1 do
        if band(rshift(rest, i), 1) == 1 then rest = bxor(rest, lshift(generator, i - bits)) end
    end
    return rest
end

-- Rows of true for dark, or nil when the text is too long.
return function(text)
    local version
    for i, one in ipairs(versions) do
        if #text + (i < 10 and 2 or 3) <= one[1] then version = i break end
    end
    if not version then return end
    local capacity, extra, blocks = unpack(versions[version])

    local bits = {}
    local function put(value, count)
        for i = count - 1, 0, -1 do bits[#bits + 1] = band(rshift(value, i), 1) end
    end
    put(4, 4)
    put(#text, version < 10 and 8 or 16)
    for i = 1, #text do put(text:byte(i), 8) end
    put(0, math.min(4, capacity * 8 - #bits))
    while #bits % 8 ~= 0 do bits[#bits + 1] = 0 end
    local bytes = {}
    for i = 1, #bits, 8 do
        local byte = 0
        for j = i, i + 7 do byte = byte * 2 + bits[j] end
        bytes[#bytes + 1] = byte
    end
    local pad = 0xEC
    while #bytes < capacity do
        bytes[#bytes + 1] = pad
        pad = bxor(pad, 0xEC, 0x11)
    end

    local parts, checks, at = {}, {}, 0
    local short = math.floor(capacity / blocks)
    for i = 1, blocks do
        local length = short + (i > blocks - capacity % blocks and 1 or 0)
        parts[i] = { unpack(bytes, at + 1, at + length) }
        checks[i] = correction(parts[i], extra)
        at = at + length
    end
    local stream = {}
    for i = 1, short + 1 do
        for _, part in ipairs(parts) do stream[#stream + 1] = part[i] end
    end
    for i = 1, extra do
        for _, check in ipairs(checks) do stream[#stream + 1] = check[i] end
    end

    -- Everything counts from 0. Set once means it is no data.
    local size = 17 + version * 4
    local dark, fixed = {}, {}
    for y = 0, size - 1 do dark[y], fixed[y] = {}, {} end
    local function set(x, y, on)
        if x >= 0 and y >= 0 and x < size and y < size then dark[y][x], fixed[y][x] = on, true end
    end
    for i = 0, size - 1 do
        set(i, 6, i % 2 == 0)
        set(6, i, i % 2 == 0)
    end
    for _, corner in ipairs { { 3, 3 }, { size - 4, 3 }, { 3, size - 4 } } do
        for y = -4, 4 do
            for x = -4, 4 do
                local ring = math.max(math.abs(x), math.abs(y))
                set(corner[1] + x, corner[2] + y, ring ~= 2 and ring ~= 4)
            end
        end
    end
    local places = alignment[version]
    for i, y in ipairs(places) do
        for j, x in ipairs(places) do
            if not ((i == 1 and (j == 1 or j == #places)) or (i == #places and j == 1)) then
                for dy = -2, 2 do
                    for dx = -2, 2 do set(x + dx, y + dy, math.max(math.abs(dx), math.abs(dy)) ~= 1) end
                end
            end
        end
    end
    -- The lowest correction is 1, the mask 0.
    local form = bxor(lshift(8, 10) + remainder(8, 10, 0x537), 0x5412)
    local function formBit(i) return band(rshift(form, i), 1) == 1 end
    for i = 0, 5 do set(8, i, formBit(i)) end
    set(8, 7, formBit(6))
    set(8, 8, formBit(7))
    set(7, 8, formBit(8))
    for i = 9, 14 do set(14 - i, 8, formBit(i)) end
    for i = 0, 7 do set(size - 1 - i, 8, formBit(i)) end
    for i = 8, 14 do set(8, size - 15 + i, formBit(i)) end
    set(8, size - 8, true)
    if version >= 7 then
        local value = lshift(version, 12) + remainder(version, 12, 0x1F25)
        for i = 0, 17 do
            local on, a, b = band(rshift(value, i), 1) == 1, size - 11 + i % 3, math.floor(i / 3)
            set(a, b, on)
            set(b, a, on)
        end
    end

    local index, column, up = 0, size - 1, true
    while column > 0 do
        if column == 6 then column = 5 end
        for step = 0, size - 1 do
            local y = up and size - 1 - step or step
            for x = column, column - 1, -1 do
                if not fixed[y][x] then
                    local byte = stream[math.floor(index / 8) + 1] or 0
                    local on = band(rshift(byte, 7 - index % 8), 1) == 1
                    dark[y][x] = on ~= ((x + y) % 2 == 0)
                    index = index + 1
                end
            end
        end
        up = not up
        column = column - 2
    end
    return dark, size
end
