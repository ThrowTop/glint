-- Start a stopwatch.
--
-- "watch" starts a stopwatch, then shows it: Enter takes a round, and it runs on while the launcher is closed.

local state = glint.load() or {}

local function shown(seconds)
    local hours, minutes = math.floor(seconds / 3600), math.floor(seconds / 60) % 60
    return hours > 0 and ("%d:%02d:%02d"):format(hours, minutes, seconds % 60) or ("%d:%02d"):format(minutes, seconds % 60)
end

local function keep(change)
    return function()
        change()
        glint.save(state)
    end
end

glint.command("watch", { title = "Stopwatch", subtitle = "Runs on while the launcher is closed", symbol = "stopwatch", words = "time measure lap" },
    function()
        if not state.start then
            return { { title = "Start", symbol = "play", keepOpen = true, action = keep(function() state = { start = os.time(), rounds = {} } end) } }
        end
        -- The panel is open: once a second is enough.
        while true do
            local now = state.stopped or os.time()
            local rounds = state.rounds or {}
            local last = rounds[#rounds] or state.start
            local rows = { { title = shown(now - state.start), subtitle = state.stopped and "Stopped" or #rounds > 0 and "This round " .. shown(now - last) or "Since " .. os.date("%H:%M:%S", state.start),
                symbol = "stopwatch", actions = {
                    state.stopped and { title = "Go On", symbol = "play", keepOpen = true, action = keep(function()
                        local pause = os.time() - state.stopped
                        state.start, state.stopped = state.start + pause, nil
                        for i, round in ipairs(state.rounds) do state.rounds[i] = round + pause end
                    end) } or { title = "Round", symbol = "plus", keepOpen = true, action = keep(function() table.insert(state.rounds, os.time()) end) },
                    not state.stopped and { title = "Stop", symbol = "stop", shortcut = "ctrl+s", keepOpen = true,
                        action = keep(function() state.stopped = os.time() end) }
                        or { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+s", action = function() glint.copy(shown(now - state.start)) end },
                    { title = "Set Back", symbol = "arrow.clockwise", shortcut = "ctrl+delete", keepOpen = true, action = keep(function() state = {} end) },
                } } }
            for i = #rounds, 1, -1 do
                rows[#rows + 1] = { title = "Round " .. i, subtitle = shown(rounds[i] - (rounds[i - 1] or state.start)), symbol = "flag" }
            end
            if state.stopped then return rows end
            glint.show(rows)
            glint.wait(1)
        end
    end)
