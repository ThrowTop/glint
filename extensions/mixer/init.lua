-- Change the volume of one program: "vol spotify 40".
--
-- "vol" lists the programs that play something, as Windows' volume mixer does. Enter mutes one, Ctrl+Right and Ctrl+Left make it
-- louder and quieter, and with a number, "vol spotify 40", Enter sets it.

local step = glint.option("step", { title = "Step", about = "Percent, for louder and quieter", default = 5, min = 1, max = 25 })

-- The programs, each with all it plays: one can play on several devices, or several things.
local function programs()
    local all, by = {}, {}
    for _, session in ipairs(glint.audio()) do
        local file = session.path:match("([^\\]+)$")
        local key = session.system and "system" or session.path ~= "" and session.path:lower() or session.id
        local program = by[key]
        if not program then
            program = { title = session.system and "System Sounds" or session.name ~= "" and session.name
                or file and file:gsub("%.[eE][xX][eE]$", "") or "Process " .. session.process,
                file = file or "", path = session.path, volume = session.volume, muted = true, ids = {}, devices = {} }
            by[key], all[#all + 1] = program, program
        end
        program.ids[#program.ids + 1] = session.id
        program.volume = math.max(program.volume, session.volume)
        program.muted = program.muted and session.muted
        program.active = program.active or session.active
        if not program.devices[session.device] then
            program.devices[session.device] = true
            program.devices[#program.devices + 1] = session.device
        end
    end
    -- What plays now first, then by name, so that a row stays in its place while its volume changes.
    table.sort(all, function(a, b)
        if a.active ~= b.active then return a.active == true end
        if a.title:lower() ~= b.title:lower() then return a.title:lower() < b.title:lower() end
        return a.ids[1] < b.ids[1]
    end)
    return all
end

local function set(program, volume)
    -- Whoever changes the volume wants to hear it.
    return function() glint.setAudio(program.ids, { volume = math.max(0, math.min(1, volume)), muted = false }) end
end

glint.command("vol", { title = "Volume of a Program", subtitle = "Louder, quieter or muted", symbol = "slider.horizontal.3",
    words = "sound audio mixer mute loud quiet" }, function(query)
    local name, number = query:match("^(.-)%s*(%d+)%s*%%?%s*$")
    -- "vol 7zip" is no number, but "vol 40" is.
    if number and (tonumber(number) > 100 or name == nil) then name, number = nil, nil end
    name = (name or query):lower()
    local rows = {}
    for _, program in ipairs(programs()) do
        if (program.title .. " " .. program.file):lower():find(name, 1, true) then
            local percent = math.floor(program.volume * 100 + 0.5)
            local mute = { title = program.muted and "Unmute" or "Mute", symbol = program.muted and "speaker.wave.2" or "speaker.slash",
                shortcut = number and "ctrl+enter" or nil, keepOpen = true,
                action = function() glint.setAudio(program.ids, { muted = not program.muted }) end }
            local row = { title = program.title, subtitle = (program.active and "Playing" or "Silent") .. " on " .. table.concat(program.devices, ", "),
                iconOf = program.path ~= "" and program.path or nil, symbol = program.muted and "speaker.slash" or "speaker.wave.2",
                accessory = program.muted and "Muted" or percent .. " %", progress = program.muted and 0 or program.volume, actions = { mute,
                    { title = "Louder", symbol = "plus", shortcut = "ctrl+right", keepOpen = true, action = set(program, (percent + step) / 100) },
                    { title = "Quieter", symbol = "minus", shortcut = "ctrl+left", keepOpen = true, action = set(program, (percent - step) / 100) },
                } }
            if number then
                table.insert(row.actions, 1, { title = "Set to " .. tonumber(number) .. " %", symbol = "slider.horizontal.3", keepOpen = true,
                    action = set(program, tonumber(number) / 100) })
            end
            rows[#rows + 1] = row
        end
    end
    if #rows == 0 then rows[1] = { title = name == "" and "No program plays anything" or "No such program plays anything", symbol = "speaker.slash" } end
    return rows
end)
