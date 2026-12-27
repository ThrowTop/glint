-- Convert units: "10 km to mi", "72 f in c".
--
-- "10 km to mi", "72 f in c", "5 ft": lengths, weights, temperatures, volumes, speeds, areas, data and times.

local groups = {
    { m = 1, km = 1000, cm = 0.01, mm = 0.001, um = 1e-6, nm = 1e-9, mi = 1609.344, yd = 0.9144, ft = 0.3048, ["in"] = 0.0254,
        nmi = 1852, ly = 9.4607e15 },
    { kg = 1, g = 0.001, mg = 1e-6, t = 1000, lb = 0.45359237, oz = 0.028349523, st = 6.35029318 },
    { l = 1, ml = 0.001, cl = 0.01, dl = 0.1, m3 = 1000, gal = 3.785411784, qt = 0.946352946, pt = 0.473176473,
        cup = 0.2365882365, floz = 0.0295735296, tbsp = 0.0147867648, tsp = 0.0049289216 },
    { ["m/s"] = 1, kmh = 1 / 3.6, mph = 0.44704, kn = 0.514444 },
    { m2 = 1, km2 = 1e6, cm2 = 1e-4, ha = 1e4, acre = 4046.8564224, ft2 = 0.09290304, sqft = 0.09290304 },
    { b = 1, kb = 1e3, mb = 1e6, gb = 1e9, tb = 1e12, pb = 1e15, kib = 2 ^ 10, mib = 2 ^ 20, gib = 2 ^ 30, tib = 2 ^ 40,
        bit = 1 / 8, kbit = 125, mbit = 125e3, gbit = 125e6 },
    { s = 1, ms = 1e-3, us = 1e-6, min = 60, h = 3600, day = 86400, week = 604800, month = 2629746, year = 31556952 },
    { j = 1, kj = 1000, cal = 4.184, kcal = 4184, wh = 3600, kwh = 3.6e6 },
    { hp = 745.699872, w = 1, kw = 1000, ps = 735.49875 },
    { pa = 1, hpa = 100, kpa = 1000, bar = 1e5, psi = 6894.757293, atm = 101325 },
    { deg = math.pi / 180, rad = 1 },
}
local shown = {
    mi = "miles", ft = "feet", ["in"] = "inches", yd = "yards", lb = "pounds", oz = "ounces", l = "liters", gal = "US gallons",
    kmh = "km/h", c = "°C", f = "°F", k = "K", kb = "kB", mb = "MB", gb = "GB", tb = "TB", pb = "PB", kib = "KiB", mib = "MiB",
    gib = "GiB", tib = "TiB", b = "bytes", mbit = "Mbit", gbit = "Gbit", kbit = "kbit", kwh = "kWh", hp = "hp", m2 = "m²",
    m3 = "m³", km2 = "km²", cm2 = "cm²", ft2 = "ft²", h = "hours", s = "seconds", min = "minutes", day = "days", week = "weeks",
    month = "months", year = "years", deg = "°",
}
local other = {
    mile = "mi", miles = "mi", foot = "ft", feet = "ft", ["'"] = "ft", inch = "in", inches = "in", ['"'] = "in", yard = "yd",
    yards = "yd", meter = "m", meters = "m", metre = "m", metres = "m", kilometers = "km", kilometres = "km", pound = "lb",
    pounds = "lb", lbs = "lb", ounce = "oz", ounces = "oz", kilo = "kg", kilos = "kg", gram = "g", grams = "g", stone = "st",
    liter = "l", liters = "l", litre = "l", litres = "l", gallon = "gal", gallons = "gal", cups = "cup", ["km/h"] = "kmh",
    kph = "kmh", knots = "kn", ["°c"] = "c", ["°f"] = "f", celsius = "c", fahrenheit = "f", kelvin = "k", bytes = "b", byte = "b",
    bits = "bit", hour = "h", hours = "h", hr = "h", hrs = "h", second = "s", seconds = "s", sec = "s", minute = "min",
    minutes = "min", mins = "min", days = "day", d = "day", weeks = "week", months = "month", years = "year", acres = "acre",
    ["m²"] = "m2", ["ft²"] = "ft2", ["m³"] = "m3", ["fl oz"] = "floz", degrees = "deg",
}
-- What a value without a target is turned into.
local usual = {
    m = { "ft", "in" }, km = { "mi" }, cm = { "in" }, mm = { "in" }, mi = { "km" }, ft = { "m", "cm" }, ["in"] = { "cm", "mm" },
    yd = { "m" }, kg = { "lb" }, g = { "oz" }, lb = { "kg" }, oz = { "g" }, st = { "kg" }, l = { "gal", "cup" },
    gal = { "l" }, cup = { "ml" }, floz = { "ml" }, kmh = { "mph" }, mph = { "kmh" }, c = { "f" }, f = { "c" }, acre = { "m2" },
    mib = { "mb" }, gib = { "gb" }, tib = { "tb" }, tb = { "tib" }, gb = { "gib" }, hp = { "kw" }, psi = { "bar" }, bar = { "psi" },
    kcal = { "kj" }, ft2 = { "m2" },
}

local toKelvin = { c = function(v) return v + 273.15 end, f = function(v) return (v + 459.67) * 5 / 9 end, k = function(v) return v end }
local fromKelvin = { c = function(v) return v - 273.15 end, f = function(v) return v * 9 / 5 - 459.67 end, k = function(v) return v end }

local function convert(value, from, to)
    if toKelvin[from] and toKelvin[to] then return fromKelvin[to](toKelvin[from](value)) end
    for _, group in ipairs(groups) do
        if group[from] and group[to] then return value * group[from] / group[to] end
    end
end

local function name(text)
    text = text:lower()
    return other[text] or text
end

glint.query(function(query)
    local value, rest = query:match("^%s*(-?%d[%d.,]*)%s*(.+)$")
    value = value and tonumber((value:gsub(",", ".")))
    if not value then return end
    local from, to = rest:match("^(%S+)%s+[tT][oO]%s+(%S+)%s*$")
    if not from then from, to = rest:match("^(%S+)%s+[iI][nN]%s+(%S+)%s*$") end
    from = name(from or rest:match("^(%S+)%s*$") or "")
    local rows = {}
    for _, target in ipairs(to and { name(to) } or usual[from] or {}) do
        local result = convert(value, from, target)
        if result then
            local text = ("%.6g"):format(result)
            rows[#rows + 1] = {
                title = text .. " " .. (shown[target] or target),
                subtitle = ("%g %s"):format(value, shown[from] or from),
                symbol = "ruler",
                actionTitle = "Copy",
                action = function() glint.copy(text) end,
            }
        end
    end
    return rows
end)
