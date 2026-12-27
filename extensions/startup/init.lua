-- Manage startup programs and Windows services: "startup", "service name".
--
-- "startup" lists the programs that start with Windows, "service name" Windows' services.

local places = {
    { "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", "Yours" },
    { "HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", "For all users" },
    { "HKLM\\Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run", "For all users" },
}

glint.command("startup", { title = "Startup Programs", subtitle = "What starts with Windows", symbol = "power",
    words = "autostart login boot" }, function(query)
    local rows = {}
    for _, place in ipairs(places) do
        local result = glint.execute { program = "reg", arguments = { "query", place[1] } }
        for name, command in (result and result.output or ""):gmatch("\n    ([^\r\n]-)    REG_[%u_]+    ([^\r\n]*)") do
            if (name .. command):lower():find(query:lower(), 1, true) then
                local program = command:match('^"([^"]+)"') or command:match("^(.-%.exe)") or command
                local row = { title = name, subtitle = command, file = program, symbol = "app", accessory = place[2], actions = {} }
                if place[1]:match("^HKCU") then
                    row.actions[1] = { title = "Do Not Start with Windows", symbol = "xmark", keepOpen = true, action = function()
                        glint.execute { program = "reg", arguments = { "delete", place[1], "/v", name, "/f" } }
                        glint.notify(name .. " no longer starts with Windows", "Its entry was: " .. command)
                    end }
                    -- Taking it out is no first action.
                    table.insert(row.actions, 1, { title = "Copy Command", symbol = "doc.on.doc", action = function() glint.copy(command) end })
                end
                rows[#rows + 1] = row
            end
        end
    end
    for _, folder in ipairs { os.getenv("APPDATA"), os.getenv("ProgramData") } do
        for _, file in ipairs(glint.list(folder .. "\\Microsoft\\Windows\\Start Menu\\Programs\\Startup") or {}) do
            if file.name ~= "desktop.ini" and file.name:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = file.name:gsub("%.lnk$", ""), subtitle = file.path, file = file.path, accessory = "Startup folder" }
            end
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
