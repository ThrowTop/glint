-- Show and copy a color: "#ff8800", "rgb(255, 136, 0)".
--
-- A color typed as "#ff8800", "f80" after a "#", "rgb(255, 136, 0)" or "hsl(32, 100%, 50%)" is shown and can be copied.

local function toHsl(r, g, b)
    r, g, b = r / 255, g / 255, b / 255
    local high, low = math.max(r, g, b), math.min(r, g, b)
    local h, s, l = 0, 0, (high + low) / 2
    local d = high - low
    if d > 0 then
        s = d / (1 - math.abs(2 * l - 1))
        if high == r then h = (g - b) / d % 6 elseif high == g then h = (b - r) / d + 2 else h = (r - g) / d + 4 end
    end
    return h * 60, s, l
end

local function fromHsl(h, s, l)
    local c = (1 - math.abs(2 * l - 1)) * s
    local x, m = c * (1 - math.abs(h / 60 % 2 - 1)), l - c / 2
    local part = math.floor(h / 60) % 6
    local rgb = ({ [0] = { c, x, 0 }, { x, c, 0 }, { 0, c, x }, { 0, x, c }, { x, 0, c }, { c, 0, x } })[part]
    local out = {}
    for i = 1, 3 do out[i] = math.floor((rgb[i] + m) * 255 + 0.5) end
    return unpack(out)
end

local function parse(text)
    text = text:lower():gsub("%s+$", "")
    local hex = text:match("^#(%x+)$") or text:match("^0x(%x%x%x%x%x%x)$")
    if hex and #hex == 3 then hex = hex:gsub(".", "%0%0") end
    if hex and (#hex == 6 or #hex == 8) then
        return tonumber(hex:sub(1, 2), 16), tonumber(hex:sub(3, 4), 16), tonumber(hex:sub(5, 6), 16)
    end
    local r, g, b = text:match("^rgba?%s*%(?%s*(%d+)[%s,]+(%d+)[%s,]+(%d+)")
    if r and tonumber(r) < 256 and tonumber(g) < 256 and tonumber(b) < 256 then
        return tonumber(r), tonumber(g), tonumber(b)
    end
    local h, s, l = text:match("^hsla?%s*%(?%s*(%d+)[%s,]+(%d+)%%?[%s,]+(%d+)")
    if h and tonumber(s) <= 100 and tonumber(l) <= 100 then
        return fromHsl(tonumber(h) % 360, tonumber(s) / 100, tonumber(l) / 100)
    end
end

glint.query(function(query)
    local r, g, b = parse(query)
    if not r then return end
    local h, s, l = toHsl(r, g, b)
    local hex = ("#%02x%02x%02x"):format(r, g, b)
    local rows = {}
    local function add(text, what, color)
        rows[#rows + 1] = { title = text, subtitle = what, color = color or hex, actionTitle = "Copy",
            action = function() glint.copy(text) end }
    end
    add(hex, "Hex")
    add(("rgb(%d, %d, %d)"):format(r, g, b), "RGB")
    add(("hsl(%.0f, %.0f%%, %.0f%%)"):format(h, s * 100, l * 100), "HSL")
    add(("{%.3ff, %.3ff, %.3ff}"):format(r / 255, g / 255, b / 255), "Fractions")
    for _, step in ipairs { { 0.2, "Lighter" }, { -0.2, "Darker" } } do
        local other = ("#%02x%02x%02x"):format(fromHsl(h, s, math.max(0, math.min(1, l + step[1]))))
        add(other, step[2], other)
    end
    local opposite = ("#%02x%02x%02x"):format(fromHsl((h + 180) % 360, s, l))
    add(opposite, "Opposite", opposite)
    return rows
end)
