-- Manage startup programs and Windows services: "startup", "service name".
--
-- "startup" lists the programs that start with Windows, "service name" Windows' services.

-- F1 shows what is known of a program: where it is registered, its command, who made it, whether it runs.

-- Reading them takes a moment, so not for every letter. Forgotten when the panel closes.
local known
glint.on("close", function() known = nil end)

local kinds = {
    registry = { short = "Registry", long = "Registry, Run key" },
    once = { short = "Once", long = "Registry, RunOnce key: only at the next sign-in" },
    policy = { short = "Policy", long = "Registry, by a policy" },
    folder = { short = "Folder", long = "Startup folder" },
    task = { short = "Task", long = "Task Scheduler" },
    package = { short = "App", long = "Windows app" },
}

-- As an argument between double quotes.
local function quoted(text) return '"' .. text:gsub('\\$', '\\\\') .. '"' end

-- What is for all users, and some tasks, only an administrator may change: Windows asks then.
local function change(program, arguments, administrator)
    if not administrator then
        local result = glint.execute { program = program, arguments = arguments }
        if result and result.code == 0 then return true end
        if program == "reg" then return false end
    end
    local line = {}
    for i, argument in ipairs(arguments) do line[i] = argument:match("^/%a+$") and argument or quoted(argument) end
    local result = glint.execute { program = "powershell", arguments = { "-NoProfile", "-Command",
        ("exit (Start-Process %s -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList '%s').ExitCode"):format(
            program, (table.concat(line, " "):gsub("'", "''"))) } }
    return result ~= nil and result.code == 0
end

-- As Task Manager does it: the entry stays and Windows passes over it. An odd first byte is off, with the time.
local function stateBytes(on)
    if on then return "020000000000000000000000" end
    local ticks, bytes = (os.time() + 11644473600) * 10000000, {}
    for i = 1, 8 do
        bytes[i] = ("%02X"):format(ticks % 256)
        ticks = math.floor(ticks / 256)
    end
    return "03000000" .. table.concat(bytes)
end

local function switch(one, on)
    local done
    if one.kind == "task" then
        done = change("schtasks", { "/change", "/tn", one.place, on and "/enable" or "/disable" })
    elseif one.kind == "package" then
        done = change("reg", { "add", one.stateKey, "/v", one.stateValue, "/t", "REG_DWORD", "/d", on and "2" or "1", "/f" })
    else
        done = change("reg", { "add", one.stateKey, "/v", one.stateValue, "/t", "REG_BINARY", "/d", stateBytes(on), "/f" }, one.everyone)
    end
    known = nil
    if not done then glint.notify(one.name .. " was not changed", "Windows did not allow it.")
    else glint.notify(one.name .. (on and " starts with Windows again" or " no longer starts with Windows")) end
end

local function showPlace(one)
    if one.kind == "folder" then return glint.showFile(one.place) end
    if one.kind == "task" then return glint.open("taskschd.msc") end
    -- The Registry Editor opens at the key it showed last.
    local key = one.place:gsub("^HKCU", "HKEY_CURRENT_USER"):gsub("^HKLM", "HKEY_LOCAL_MACHINE")
    glint.execute { program = "reg", arguments = { "add", "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit",
        "/v", "LastKey", "/t", "REG_SZ", "/d", "Computer\\" .. key, "/f" } }
    glint.run("regedit", { "-m" })
end

local function factsOf(one, memory)
    local facts = {}
    local function add(name, value) if value and value ~= "" then facts[#facts + 1] = { name, value } end end
    add("Starts", one.on and "Yes" or one.since > 0 and "No, off since " .. os.date("%Y-%m-%d", one.since) or "No, switched off")
    add("Registered in", kinds[one.kind].long)
    add("Where", one.place)
    add("When", one.trigger)
    add("For", one.everyone and "All users" or "You")
    if one.elevated then add("Rights", "Administrator") end
    add("Command", one.command)
    if one.missing then add("Problem", "The program is not there: " .. one.program) end
    if one.lastRun > 0 then
        -- What still runs, and what was not started because it does, is no failure.
        local fine = one.lastResult == 0 or one.lastResult >= 0x41300 and one.lastResult <= 0x41308
        add("Last run", os.date("%Y-%m-%d %H:%M", one.lastRun) .. (fine and "" or (", result 0x%X"):format(one.lastResult)))
    end
    if one.description ~= one.name then add("Program", one.description) end
    add("Made by", one.publisher)
    add("Version", one.version)
    if memory then add("Runs now", glint.size(memory)) end
    return facts
end

local function rowOf(one, memory)
    local kind = kinds[one.kind]
    local actions = { { title = "Copy Command", symbol = "doc.on.doc", action = function() glint.copy(one.command) end } }
    if one.stateKey ~= "" or one.kind == "task" then
        actions[#actions + 1] = { title = one.on and "Do Not Start with Windows" or "Start with Windows", symbol = "power", keepOpen = true,
            action = function() switch(one, not one.on) end }
    end
    actions[#actions + 1] = { title = one.kind == "folder" and "Show in Startup Folder" or one.kind == "task" and "Open Task Scheduler"
        or "Show in Registry Editor", symbol = "folder", action = function() showPlace(one) end }
    if not one.everyone and (one.kind == "registry" or one.kind == "once") then
        actions[#actions + 1] = { title = "Remove the Entry", symbol = "trash", keepOpen = true,
            confirm = "Deletes it from the registry. Switched off, it could come back.", action = function()
                local done = change("reg", { "delete", one.place, "/v", one.name, "/f" })
                known = nil
                glint.notify(done and one.name .. " is removed" or one.name .. " was not removed", done and "Its command was: " .. one.command or nil)
            end }
    end
    return {
        title = one.name,
        subtitle = one.missing and "The program is not there: " .. one.program or one.command,
        file = one.program ~= "" and one.program or nil,
        iconOf = one.icon ~= "" and one.icon or nil,
        symbol = one.kind == "task" and "clock" or "app",
        accessory = one.on and kind.short or kind.short .. " · Off",
        preview = { facts = factsOf(one, memory), open = false },
        actions = actions,
    }
end

glint.command("startup", { title = "Startup Programs", subtitle = "What starts with Windows", symbol = "power",
    words = "autostart login boot" }, function(query)
    known = known or glint.startupEntries()
    local memory = {}
    for _, process in ipairs(glint.processes()) do
        local path = process.path:lower()
        if process.memory and path ~= "" then memory[path] = (memory[path] or 0) + process.memory end
    end
    local rows = {}
    for _, one in ipairs(known) do
        if (one.name .. "\n" .. one.command .. "\n" .. one.publisher):lower():find(query:lower(), 1, true) then
            rows[#rows + 1] = rowOf(one, memory[one.program:lower()])
        end
    end
    rows[#rows + 1] = { title = "Startup Apps in Windows Settings", symbol = "gear", action = function() glint.open("ms-settings:startupapps") end }
    return rows
end)

glint.command("service", { title = "Services", subtitle = "Of Windows, running or not", symbol = "gearshape", words = "windows daemon" },
    function(query)
        local result = glint.execute { program = "sc", arguments = { "query", "type=", "service", "state=", "all", "bufsize=", "200000" } }
        local rows = {}
        for name, title, state in (result and result.output or ""):gmatch("SERVICE_NAME: ([^\r\n]+)[\r\n]+DISPLAY_NAME: ([^\r\n]+).-STATE%s*:%s*%d+%s+(%u+)") do
            if (name .. " " .. title):lower():find(query:lower(), 1, true) then
                local function change(what)
                    return { title = what, symbol = what == "Stop" and "stop" or what == "Start" and "play" or "arrow.clockwise", action = function()
                        -- Windows asks for permission.
                        glint.run("powershell", { "-NoProfile", "-Command", ("Start-Process powershell -Verb RunAs -WindowStyle Hidden "
                            .. "-ArgumentList '-NoProfile -Command %s-Service ''%s'''"):format(what, name) }, true)
                    end }
                end
                local running = state == "RUNNING"
                rows[#rows + 1] = { title = title, subtitle = name, symbol = running and "checkmark.circle" or "gearshape",
                    accessory = state:lower(), actions = { { title = "Copy Name", symbol = "doc.on.doc", action = function() glint.copy(name) end },
                        change(running and "Restart" or "Start"), running and change("Stop") or nil } }
                if #rows == 100 then break end
            end
        end
        return rows
    end)
