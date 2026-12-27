-- List what is installed and uninstall it.
--
-- "apps" lists the installed programs and Windows apps, the latest first, "apps disc" those of that name. The right arrow shows what can be
-- done with one: uninstall it, open its folder, copy its path.

-- Reading them takes a quarter of a second, so not for every letter. Forgotten when the panel closes.
local known
glint.on("close", function() known = nil end)

local function size(bytes)
    if bytes >= 2 ^ 30 then return ("%.1f GB"):format(bytes / 2 ^ 30) end
    return bytes > 0 and ("%.0f MB"):format(math.max(1, bytes / 2 ^ 20)) or nil
end

-- "27 Dec", with the year when it is another.
local function date(time)
    if time <= 0 then return nil end
    return (os.date(os.date("%Y", time) == os.date("%Y") and "%d %b" or "%d %b %Y", time):gsub("^0", ""))
end

local function uninstall(app)
    if not app.package then
        if not glint.uninstall(app.id) then glint.notify(app.title, "Its uninstaller did not start.") end
        return
    end
    glint.activity { title = app.title, text = "Uninstalling" }
    local result = glint.execute { program = "powershell", arguments = { "-NoProfile", "-NonInteractive", "-Command",
        "$ProgressPreference = 'SilentlyContinue'; Remove-AppxPackage -Package '" .. app.id:gsub("'", "''") .. "' -ErrorAction Stop" } }
    local good = result and result.code == 0
    local text = good and "Uninstalled" or "Windows could not uninstall it"
    glint.activity { text = text, failed = not good }
    glint.notify(app.title, text)
end

-- Some uninstallers begin without a question, so this one comes first.
local function ask(app)
    return function()
        return { { title = "Uninstall " .. app.title, subtitle = app.package and "It is removed at once" or "Starts its uninstaller",
            iconOf = app.icon, symbol = "trash", actionTitle = "Uninstall", action = function() uninstall(app) end } }
    end
end

-- Those that have all the words. Of a title from the Start menu ("Git Bash") not all need to be there.
local function find(apps, query)
    local words = {}
    for word in query:lower():gmatch("%S+") do words[#words + 1] = word end
    repeat
        local found = {}
        for _, app in ipairs(apps) do
            local text, all = (app.title .. " " .. app.publisher):lower(), true
            for _, word in ipairs(words) do all = all and text:find(word, 1, true) end
            if all then found[#found + 1] = app end
        end
        if #found > 0 or #words < 2 then return found end
        words[#words] = nil
    until false
end

glint.command("apps", { title = "Installed Apps", subtitle = "Uninstall one or open its folder", symbol = "square.grid.2x2",
    words = "uninstall remove programs software" }, function(query)
    known = known or glint.apps()
    local rows = {}
    for i, app in ipairs(find(known, query)) do
        local actions = {}
        local function add(title, symbol, shortcut, action, page)
            actions[#actions + 1] = { title = title, symbol = symbol, shortcut = shortcut, action = action, page = page }
        end
        if app.folder ~= "" then
            add("Open Folder", "folder", "ctrl+o", function() glint.open(app.folder) end)
        else
            add("Copy Name", "doc.on.doc", nil, function() glint.copy(app.title) end)
        end
        add("Uninstall", "trash", nil, nil, ask(app))
        if app.folder ~= "" then
            add("Copy Path", "doc.on.doc", "ctrl+shift+c", function() glint.copy(app.folder) end)
            add("Copy Name", "doc.on.doc", nil, function() glint.copy(app.title) end)
        end
        if app.package and app.icon ~= "" then
            add("Open", "arrow.up.forward.app", nil, function() glint.open(app.icon) end)
        end
        if app.command ~= "" then
            add("Copy Uninstall Command", "terminal", nil, function() glint.copy(app.command) end)
        end
        local about = {}
        for _, part in ipairs { app.version, app.publisher, size(app.size) or "" } do
            if part ~= "" then about[#about + 1] = part end
        end
        rows[i] = { title = app.title, subtitle = table.concat(about, " · "), accessory = date(app.time), iconOf = app.icon ~= "" and app.icon or nil, symbol = "app", actions = actions }
    end
    if #rows == 0 then rows[1] = { title = "Nothing of that name is installed", symbol = "app" } end
    return rows
end)
