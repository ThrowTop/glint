-- Show a month, "cal march", or count days: "day 2027-03-01", "day +45".
--
-- "cal" shows this month, "cal march" or "cal 2027-03" another one. Enter copies a date.

require("dates")

local months = { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december" }

-- The number in a circle, which Unicode has in two places: 1 to 20 and 21 to 35.
local function circled(day)
    local code = day <= 20 and 0x245F + day or 0x3250 + day - 20
    return string.char(0xE0 + math.floor(code / 4096), 0x80 + math.floor(code / 64) % 64, 0x80 + code % 64)
end

glint.command("cal", { title = "Calendar", subtitle = "A month as tiles", symbol = "calendar", words = "month week date" },
    function(query)
        local today = os.date("*t")
        local year, month = query:match("^(%d%d%d%d)%-(%d%d?)$")
        year, month = tonumber(year) or today.year, tonumber(month) or today.month
        local name = query:lower():match("^(%a%a%a+)")
        for i, each in ipairs(months) do
            if name and each:sub(1, #name) == name then 
                -- One that is over means the next one.
                month, year = i, tonumber(query:match("%d%d%d%d")) or (i < today.month and year + 1 or year)
            end
        end
        local first = os.date("*t", os.time { year = year, month = month, day = 1, hour = 12 })
        local days = os.date("*t", os.time { year = year, month = month + 1, day = 0, hour = 12 }).day
        local title = os.date("%B %Y", os.time { year = year, month = month, day = 1, hour = 12 })
        local rows = { columns = 7 }
        for _, name in ipairs { "M", "T", "W", "T", "F", "S", "S" } do rows[#rows + 1] = { title = title, symbol = name } end
        -- Weeks begin on Monday.
        for _ = 1, (first.wday + 5) % 7 do rows[#rows + 1] = { title = title, symbol = " " } end
        for day = 1, days do
            local time = os.time { year = year, month = month, day = day, hour = 12 }
            local isToday = day == today.day and month == today.month and year == today.year
            rows[#rows + 1] = { title = os.date("%A %d %B %Y", time) .. " · week " .. os.date("%V", time) .. (isToday and " · today" or ""),
                symbol = isToday and circled(day) or tostring(day), selected = isToday, actionTitle = "Copy Date",
                action = function() glint.copy(os.date("%Y-%m-%d", time)) end }
        end
        return rows
    end)
