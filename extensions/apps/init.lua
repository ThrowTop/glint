-- List what is installed and uninstall it.
--
-- "apps" lists the installed programs and Windows apps, the latest first, "apps disc" those of that name.
-- Tab lists the largest first. The right arrow shows what can be
-- done with one: uninstall it, open its folder, copy its path.

-- Reading them takes a quarter of a second, so not for every letter. Forgotten when the panel closes.
local known
glint.on("close", function() known = nil end)

local choices = glint.choices { "Recent", "Size" }
-- Many do not say how much room they take. What was counted is kept: by id, with the version it was counted for.
local counted = glint.load() or {}

-- Its folder, when that is only its own.
local function ownFolder(app, uses)
    local folder = app.folder:lower()
    if uses[folder] == 1 and folder:match("^%a:\\[^\\]+\\[^\\]") then return folder end
end

-- Counts those that do not say it. Some at a time, so that typing on loses little.
local function count(apps)
    local uses, missing, kept, own = {}, {}, {}, {}
    for _, app in ipairs(apps) do uses[app.folder:lower()] = (uses[app.folder:lower()] or 0) + 1 end
    for _, app in ipairs(apps) do
        local before = counted[app.id]
        if app.size == 0 and ownFolder(app, uses) then
            own[#own + 1] = app
            -- Games grow without another version.
            if before and before.version == app.version and os.time() - before.time < 7 * 86400 then kept[app.id] = before
            else missing[#missing + 1] = app end
        end
    end
    counted = kept
    for first = 1, #missing, 16 do
        local folders = {}
        for i = first, math.min(first + 15, #missing) do folders[#folders + 1] = missing[i].folder end
        local sizes = glint.folderSizes(folders)
        for i = first, math.min(first + 15, #missing) do
            counted[missing[i].id] = { version = missing[i].version, size = sizes[missing[i].folder], time = os.time() }
        end
        glint.save(counted)
    end
    -- What lies in the folder of another, as games do in Steam's, is not counted there too. The innermost first.
    table.sort(own, function(a, b) return #a.folder > #b.folder end)
    for _, app in ipairs(own) do
        local inside, taken = app.folder:lower() .. "\\", 0
        for _, other in ipairs(apps) do
            if other.folder:lower():sub(1, #inside) == inside then taken = taken + other.size end
        end
        app.size = math.max(counted[app.id].size - taken, 0)
    end
end

-- "27 Dec", with the year when it is another.
local function date(time)
    if time <= 0 then return nil end
    return (os.date(os.date("%Y", time) == os.date("%Y") and "%d %b" or "%d %b %Y", time):gsub("^0", ""))
end

local function joined(parts)
    local all = {}
    for _, part in ipairs(parts) do if part ~= "" then all[#all + 1] = part end end
    return table.concat(all, " · ")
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
    local bySize = choices.chosen == 2
    if bySize and not known.counted then
        glint.show { { title = "Adding up", subtitle = "What takes how much room", symbol = "sum" }, choices = choices }
        count(known)
        known.counted = true
    end
    local rows, found = { choices = choices }, find(known, query)
    if bySize then
        table.sort(found, function(a, b)
            if a.size ~= b.size then return a.size > b.size end
            return a.title:lower() < b.title:lower()
        end)
    end
    for i, app in ipairs(found) do
        local actions = {}
        local function add(title, symbol, shortcut, action, confirm)
            actions[#actions + 1] = { title = title, symbol = symbol, shortcut = shortcut, action = action, confirm = confirm }
        end
        if app.folder ~= "" then
            add("Open Folder", "folder", "ctrl+o", function() glint.open(app.folder) end)
        else
            add("Copy Name", "doc.on.doc", nil, function() glint.copy(app.title) end)
        end
        -- Some uninstallers begin without a question, so one comes first.
        add("Uninstall", "trash", nil, function() uninstall(app) end, app.package and "It is removed at once" or "Starts its uninstaller")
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
        local size, day = app.size > 0 and glint.size(app.size) or "", date(app.time)
        local about = joined { app.version, app.publisher, bySize and (day or "") or size }
        rows[i] = { title = app.title, subtitle = about, accessory = bySize and size or not bySize and day or nil,
            info = joined { app.version, size, day and "Installed " .. day or "" }, iconOf = app.icon ~= "" and app.icon or nil, symbol = "app", actions = actions }
    end
    if #rows == 0 then rows[1] = { title = "Nothing of that name is installed", symbol = "app" } end
    return rows
end)
