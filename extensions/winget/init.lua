-- "get name" finds programs with winget. Enter installs one, which goes on while the launcher is closed.

local function install(id, title, verb)
    return function()
        launcher.activity { title = title, text = verb .. "ing" }
        local result, problem = launcher.execute { program = "winget", arguments = { verb:lower(), "--id", id, "--exact",
            "--silent", "--disable-interactivity", "--accept-source-agreements",
            verb == "Install" and "--accept-package-agreements" or nil } }
        if result and result.code == 0 then
            launcher.activity { text = verb .. "ed" }
            launcher.notify(title, verb .. "ed")
        else
            local last = problem or ""
            for line in (result and result.output or ""):gmatch("[^\r\n]+") do
                if line:match("%a%a") then last = line end
            end
            launcher.activity { text = last, failed = true }
            launcher.notify(title, last)
        end
    end
end

-- winget only writes a table for people: the columns begin where their headings do.
local function parse(output)
    local places, found
    for line in output:gmatch("[^\r\n]+") do
        line = line:gsub("^[%s%-\\|/]*\r", "")
        if found then
            local cells = {}
            for i, place in ipairs(places) do
                cells[i] = line:sub(place, (places[i + 1] or 0) - 1):gsub("%s+$", "")
            end
            if cells[2] and cells[2]:match("^%S+$") then found[#found + 1] = cells end
        elseif line:match("^%-%-%-+$") then
            found = {}
        else
            places = {}
            for place in line:gmatch("()%S+") do places[#places + 1] = place end
        end
    end
    return found or {}
end

launcher.command("get", { title = "Install a Program", subtitle = "With winget", symbol = "square.and.arrow.down",
    words = "winget package download" }, function(query)
    if #query < 2 then return end
    launcher.wait(0.35)
    local result, problem = launcher.execute { program = "winget", arguments = { "search", query, "--count", "40",
        "--source", "winget", "--disable-interactivity", "--accept-source-agreements" } }
    if not result then return { { title = "winget does not start", subtitle = problem, symbol = "exclamationmark.triangle" } } end
    local rows = {}
    for i, cells in ipairs(parse(result.output)) do
        local title, id, version = cells[1], cells[2], cells[3]
        rows[i] = { title = title, subtitle = id, accessory = version, symbol = "cube", actions = {
            { title = "Install", symbol = "square.and.arrow.down", action = install(id, title, "Install") },
            { title = "Show on winget.run", symbol = "globe", shortcut = "ctrl+o",
                action = function() launcher.open("https://winget.run/pkg/" .. id:gsub("%.", "/", 1)) end },
            { title = "Uninstall", symbol = "trash", action = install(id, title, "Uninstall") },
            { title = "Copy Name for winget", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                action = function() launcher.copy(id) end },
        } }
    end
    if #rows == 0 then rows[1] = { title = "Nothing found", subtitle = query, symbol = "cube" } end
    return rows
end)
