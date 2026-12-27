-- Find recently opened files and folders.
--
-- "r name" lists the files and folders opened lately, as Windows remembers them.

local folder = glint.userFolder("home") .. "\\AppData\\Roaming\\Microsoft\\Windows\\Recent"

glint.command("r", { title = "Recent Files", subtitle = "What was opened lately", symbol = "clock", words = "last" },
    function(query)
        local found = {}
        for _, file in ipairs(glint.list(folder) or {}) do
            local name = file.name:match("^(.*)%.lnk$")
            -- Addresses of apps are kept there too.
            if name and not name:match("^ms%-") and name:lower():find(query:lower(), 1, true) then
                file.name = name
                found[#found + 1] = file
            end
        end
        table.sort(found, function(a, b) return a.time > b.time end)
        local rows = {}
        for i = 1, math.min(#found, 60) do
            local file = found[i]
            rows[i] = { title = file.name, file = file.path, accessory = os.date("%d %b %H:%M", file.time),
                action = function() glint.open(file.path) end }
        end
        return rows
    end)
