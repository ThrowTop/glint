-- Show the time in other cities: "time tokyo".
--
-- "time tokyo" tells the time in other places; "time" shows those of the settings. "time 15:00 tokyo" says when that is
-- here. Daylight saving time comes from Windows' own list of time zones.

local places = glint.option("places", { title = "Places", default = { "London", "New York", "Los Angeles", "Tokyo", "Sydney" } })
-- Cities and countries that Windows' names of the zones do not have.
local also = {
    ["new york"] = "Eastern Standard Time", ["boston"] = "Eastern Standard Time", ["miami"] = "Eastern Standard Time",
    ["toronto"] = "Eastern Standard Time", ["washington"] = "Eastern Standard Time",
    ["los angeles"] = "Pacific Standard Time", ["san francisco"] = "Pacific Standard Time", ["seattle"] = "Pacific Standard Time",
    ["california"] = "Pacific Standard Time", ["chicago"] = "Central Standard Time", ["texas"] = "Central Standard Time",
    ["denver"] = "Mountain Standard Time", ["germany"] = "W. Europe Standard Time", ["netherlands"] = "W. Europe Standard Time",
    ["france"] = "Romance Standard Time", ["spain"] = "Romance Standard Time", ["portugal"] = "GMT Standard Time",
    ["poland"] = "Central European Standard Time", ["ukraine"] = "FLE Standard Time", ["finland"] = "FLE Standard Time",
    ["china"] = "China Standard Time", ["shanghai"] = "China Standard Time", ["japan"] = "Tokyo Standard Time",
    ["korea"] = "Korea Standard Time", ["india"] = "India Standard Time", ["dubai"] = "Arabian Standard Time",
    ["australia"] = "AUS Eastern Standard Time", ["melbourne"] = "AUS Eastern Standard Time",
    ["brazil"] = "E. South America Standard Time", ["new zealand"] = "New Zealand Standard Time", ["utc"] = "UTC",
}
local zones

-- Every zone with how far it is from UTC now, asked once a day.
local function read()
    if zones and os.time() - zones.at < 86400 then return end
    local result = glint.execute { program = "powershell", arguments = { "-NoProfile", "-Command",
        "[Console]::OutputEncoding=[Text.Encoding]::UTF8; $n=[DateTime]::UtcNow; [TimeZoneInfo]::GetSystemTimeZones() | "
            .. "% { $_.Id + \"`t\" + $_.GetUtcOffset($n).TotalMinutes + \"`t\" + $_.DisplayName }" } }
    zones = { at = os.time() }
    for id, minutes, name in (result and result.output or ""):gmatch("([^\t\r\n]+)\t(%-?%d+)\t([^\r\n]*)") do
        zones[#zones + 1] = { id = id, minutes = tonumber(minutes), name = name:gsub("^%(.-%)%s*", "") }
    end
end

local function find(place)
    place = place:lower()
    local wanted = also[place]
    if not wanted then
        for name, id in pairs(also) do
            if #place > 2 and name:sub(1, #place) == place then wanted, place = id, name break end
        end
    end
    for _, zone in ipairs(zones) do
        if zone.id == wanted or (not wanted and zone.name:lower():find(place, 1, true)) then return zone end
    end
end

local function here() -- minutes from UTC
    local now = os.time()
    local utc = os.date("!*t", now)
    utc.isdst = os.date("*t", now).isdst
    return math.floor((now - os.time(utc)) / 60 + 0.5)
end

local function title(text) return (text:gsub("(%a)([%w]*)", function(a, b) return a:upper() .. b end)) end

glint.command("time", { title = "World Clock", subtitle = "The time in other places", symbol = "clock",
    words = "timezone zone utc" }, function(query)
    read()
    local rows = {}
    local hour, minute, place = query:match("^(%d%d?):?(%d?%d?)%s+(.+)$")
    if hour then
        local zone = find(place)
        if not zone then return { { title = "No such place in Windows' list", subtitle = place, symbol = "questionmark.circle" } } end
        local at = hour * 60 + (tonumber(minute) or 0) - zone.minutes + here()
        local day = at < 0 and ", the day before" or at >= 1440 and ", the next day" or ""
        at = at % 1440
        local text = ("%02d:%02d"):format(at / 60, at % 60)
        return { { title = text .. day, subtitle = ("When it is %02d:%02d in %s"):format(hour, tonumber(minute) or 0, title(place)),
            symbol = "clock", actionTitle = "Copy", action = function() glint.copy(text) end } }
    end
    for _, each in ipairs(query == "" and places or { query }) do
        local zone = find(each)
        if zone then
            local at = os.date("!%A, %H:%M", os.time() + zone.minutes * 60)
            local apart = (zone.minutes - here()) / 60
            rows[#rows + 1] = { title = at:match("%d%d:%d%d") .. "  " .. title(each), subtitle = at:match("^%a+") .. " · " .. zone.name,
                symbol = "clock", accessory = apart == 0 and "as here" or ("%+g h"):format(apart), actionTitle = "Copy",
                action = function() glint.copy(at:match("%d%d:%d%d")) end }
        end
    end
    if #rows == 0 then rows[1] = { title = "No such place in Windows' list", symbol = "questionmark.circle" } end
    return rows
end)
