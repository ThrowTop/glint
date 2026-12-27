-- Count days: "day 2027-03-01", "day +45", "day -2w".
--
-- "day 2027-03-01" tells the weekday, the week and how far it is; "day +45" and "day -2w" count from today.

local names = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" }

local function noon(year, month, day) return os.time { year = year, month = month, day = day, hour = 12 } end

local function read(text)
    local today = os.date("*t")
    local sign, count, unit = text:match("^([+-])%s*(%d+)%s*(%a?)")
    if sign then
        count = tonumber(sign .. count)
        if unit == "m" then return noon(today.year, today.month + count, today.day) end
        if unit == "y" then return noon(today.year + count, today.month, today.day) end
        return noon(today.year, today.month, today.day + count * (unit == "w" and 7 or 1))
    end
    local year, month, day = text:match("^(%d%d%d%d)%-(%d%d?)%-(%d%d?)$")
    if not year then
        local name
        day, name, year = text:lower():match("^(%d%d?)%.?%s+(%a+)%s*(%d*)$")
        if not day then name, day, year = text:lower():match("^(%a+)%s+(%d%d?),?%s*(%d*)$") end
        if not name then return end
        for i, short in ipairs(names) do
            if name:sub(1, 3) == short then month = i end
        end
        if not month then return end
        year = tonumber(year)
        -- Without a year the next one is meant.
        if not year then
            year = today.year
            if noon(year, month, day) < noon(today.year, today.month, today.day) then year = year + 1 end
        end
    end
    return noon(tonumber(year), tonumber(month), tonumber(day))
end

glint.command("day", { title = "Dates", subtitle = "Weekdays, and days between", symbol = "calendar",
    words = "date week until since countdown" }, function(query)
    local today = os.date("*t")
    local time = query == "" and noon(today.year, today.month, today.day) or read(query)
    if not time then
        return { { title = "24 dec, 2027-03-01, +45, -2w", subtitle = "What a date can look like", symbol = "calendar" } }
    end
    local days = math.floor((time - noon(today.year, today.month, today.day)) / 86400 + 0.5)
    local far = days == 0 and "Today" or days == 1 and "Tomorrow" or days == -1 and "Yesterday"
        or days > 0 and "In " .. days .. " days" or -days .. " days ago"
    local rows = {}
    local function row(title, subtitle)
        rows[#rows + 1] = { title = title, subtitle = subtitle, symbol = "calendar", actionTitle = "Copy",
            action = function() glint.copy(title) end }
    end
    row(far, math.abs(days) >= 14 and string.format("%d weeks and %d days", math.floor(math.abs(days) / 7), math.abs(days) % 7) or nil)
    row(os.date("%A, ", time) .. tonumber(os.date("%d", time)) .. os.date(" %B %Y", time))
    row(os.date("%Y-%m-%d", time))
    -- The week of a date is that of its Thursday.
    local weekday = (tonumber(os.date("%w", time)) + 6) % 7
    local thursday = time + (3 - weekday) * 86400
    row("Week " .. math.floor((tonumber(os.date("%j", thursday)) - 1) / 7) + 1, "Day " .. tonumber(os.date("%j", time)) .. " of the year")
    return rows
end)
