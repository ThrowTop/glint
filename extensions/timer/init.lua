-- Set a timer, "timer 10m tea" or "timer 18:30 train", or start a stopwatch with "watch".
--
-- "timer 10m tea", "timer 1h30m", "timer 18:30 train". It counts down among the activities and tells when it is over.

require("stopwatch")

local about = { title = "Timer", subtitle = "timer 10m tea", symbol = "timer", words = "alarm remind countdown" }

local function parse(text)
    local hour, minute, rest = text:match("^(%d%d?):(%d%d)%s*(.*)$")
    if hour and tonumber(hour) < 24 and tonumber(minute) < 60 then
        local at = os.date("*t")
        at.hour, at.min, at.sec = tonumber(hour), tonumber(minute), 0
        local seconds = os.time(at) - os.time()
        return seconds > 0 and seconds or seconds + 86400, rest
    end
    local seconds, any = 0, false
    while true do
        local number, unit, after = text:match("^(%d+%.?%d*)%s*([hms])[a-z]*%s*(.*)$")
        if not number then break end
        seconds, any, text = seconds + tonumber(number) * ({ h = 3600, m = 60, s = 1 })[unit], true, after
    end
    if not any then
        local number, after = text:match("^(%d+%.?%d*)%s*(.*)$")
        if number then return tonumber(number) * 60, after end
        return
    end
    return seconds, text
end

local function clock(seconds)
    seconds = math.max(0, math.floor(seconds + 0.5))
    if seconds >= 3600 then
        return ("%d:%02d:%02d"):format(seconds / 3600, seconds / 60 % 60, seconds % 60)
    end
    return ("%d:%02d"):format(seconds / 60, seconds % 60)
end

glint.command("timer", about, function(query)
    local seconds, title = parse(query)
    if not seconds or seconds <= 0 then
        return { { title = "How long?", subtitle = "10m, 1h30m, 45s or 18:30, and what for", symbol = "timer" } }
    end
    title = title ~= "" and title or "Timer"
    return { {
        title = title,
        subtitle = "Over at " .. os.date("%H:%M", os.time() + seconds),
        symbol = "timer",
        accessory = clock(seconds),
        actionTitle = "Start",
        action = function()
            -- It only wakes up when it is over: nobody sees it count while the launcher is closed.
            glint.activity { title = title, text = "Until " .. os.date("%H:%M:%S", os.time() + seconds) }
            glint.wait(seconds)
            glint.activity { title = title, text = "Over since " .. os.date("%H:%M") }
            glint.notify(title, "The time is over")
        end,
    } }
end)
