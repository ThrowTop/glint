-- "ext" manages extensions: "ext new name" begins one, "ext https://github.com/someone/something" installs one with git.
-- What is installed can do anything your programs can, so look at it first.

local own = launcher.dataFolder .. "\\extensions"
local bundled = launcher.folder:match("^(.*)[\\/]")

local template = [=[
-- "%s words" says what it does. The launcher shows this comment in its settings.

launcher.command("%s", { title = "%s", subtitle = "What it does", symbol = "star" }, function(query)
    return {
        {
            title = "Hello " .. query,
            subtitle = "Enter copies it",
            symbol = "smiley",
            action = function() launcher.copy("Hello " .. query) end,
        },
    }
end)
]=]

local function about(folder)
    local content = launcher.readFile(folder .. "\\init.lua")
    if not content then return end
    local first = content:match("^%-%-+%s*([^\r\n]+)")
    return first or ""
end

-- "files (f)": the name with the words that call it.
local function titled(name)
    local words = {}
    for _, each in ipairs(launcher.commands()) do
        if each.extension == name and each.keyword then words[#words + 1] = each.keyword end
    end
    return #words > 0 and name .. " (" .. table.concat(words, ", ") .. ")" or name
end

local function edit(folder) launcher.edit { folder, folder .. "\\init.lua" } end

local function new(name)
    return function()
        local folder = own .. "\\" .. name
        launcher.makeFolder(folder)
        launcher.writeFile(folder .. "\\init.lua", template:format(name, name, name:sub(1, 1):upper() .. name:sub(2)))
        -- So the Lua language server of an editor knows what the launcher offers.
        launcher.writeFile(folder .. "\\.luarc.json",
            launcher.encode { ["workspace.library"] = { bundled .. "\\launcher.d.lua" } })
        edit(folder)
        launcher.notify("New extension: " .. name, "It is there the next time the launcher opens, as every change you make.")
    end
end

local function git(arguments, title, folder)
    launcher.activity { title = title }
    local result, problem = launcher.execute { program = "git", arguments = arguments, folder = folder }
    local good = result and result.code == 0
    launcher.activity { text = good and result.output:match("([^\r\n]+)%s*$") or good and "Done"
        or problem or result.errors:match("([^\r\n]+)%s*$"), failed = not good }
    return good
end

local function install(address, name)
    return function()
        launcher.makeFolder(own)
        if not git({ "clone", "--depth", "1", "--", address, own .. "\\" .. name }, "Install " .. name) then return end
        if about(own .. "\\" .. name) then
            launcher.notify("Installed " .. name, "It is there the next time the launcher opens.")
        else
            launcher.notify(name .. " is no extension of Glint", "It has no init.lua. It stays in " .. own)
        end
    end
end

local function customize(name)
    return function()
        local folder = own .. "\\" .. name
        launcher.makeFolder(folder)
        for _, file in ipairs(launcher.list(bundled .. "\\" .. name) or {}) do
            local content = not file.folder and launcher.readFile(file.path)
            if content then launcher.writeFile(folder .. "\\" .. file.name, content) end
        end
        edit(folder)
    end
end

launcher.command("ext", { title = "Extensions", subtitle = "Make, install and change them", symbol = "puzzlepiece.extension",
    words = "plugins install lua" }, function(query)
    local address = query:match("^https?://%S+$") or (query:match("^[%w%-]+/[%w%-_.]+$") and "https://github.com/" .. query)
    if address then
        local name = address:gsub("/+$", ""):gsub("%.git$", ""):match("([^/]+)$")
        if launcher.info(own .. "\\" .. name) then
            return { { title = name .. " is installed already", symbol = "checkmark" } }
        end
        return { { title = "Install " .. name, subtitle = address, symbol = "square.and.arrow.down", actionTitle = "Install",
            action = install(address, name), actions = { { title = "Look at It First", symbol = "globe", shortcut = "ctrl+o",
                action = function() launcher.open(address) end } } } }
    end
    local wanted = query:match("^new%s+(.*)$")
    if wanted then
        local name = wanted:lower():gsub("[^%w]+", "")
        if name == "" then return { { title = "Type its name", symbol = "plus" } } end
        if launcher.info(own .. "\\" .. name) then return { { title = name .. " exists already", symbol = "checkmark" } } end
        return { { title = "New Extension: " .. name, subtitle = own .. "\\" .. name, symbol = "plus", actionTitle = "Make",
            action = new(name) } }
    end

    local rows, yours = {}, {}
    query = query:lower()
    for _, folder in ipairs(launcher.list(own) or {}) do
        local says = folder.folder and about(folder.path)
        if says then
            yours[folder.name] = true
            local title = titled(folder.name)
            if (title .. says):lower():find(query, 1, true) then
                local row = { title = title, subtitle = says, symbol = "puzzlepiece.extension", accessory = "yours",
                    actions = {
                        { title = "Edit", symbol = "pencil", action = function() edit(folder.path) end },
                        { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                            action = function() launcher.open(folder.path) end },
                        { title = "Remove", symbol = "trash", action = function() launcher.recycle(folder.path) end },
                    } }
                if launcher.info(folder.path .. "\\.git") then
                    row.accessory = "git"
                    table.insert(row.actions, 2, { title = "Update", symbol = "arrow.clockwise", action = function()
                        git({ "pull", "--ff-only" }, "Update " .. folder.name, folder.path)
                    end })
                end
                rows[#rows + 1] = row
            end
        end
    end
    if query == "" then
        rows[#rows + 1] = { title = "New Extension", subtitle = "ext new name", symbol = "plus", query = "ext new " }
        rows[#rows + 1] = { title = "Install from GitHub", subtitle = "ext someone/something", symbol = "square.and.arrow.down",
            query = "ext " }
    end
    for _, folder in ipairs(launcher.list(bundled) or {}) do
        local says = folder.folder and not yours[folder.name] and about(folder.path)
        local title = says and titled(folder.name)
        if says and (title .. says):lower():find(query, 1, true) then
            rows[#rows + 1] = { title = title, subtitle = says, symbol = "puzzlepiece.extension", actions = {
                { title = "Make a Copy to Change", symbol = "pencil", action = customize(folder.name) },
                { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                    action = function() launcher.open(folder.path) end },
            } }
        end
    end
    return rows
end)

launcher.item { title = "Update Extensions", subtitle = "Those installed with git", symbol = "arrow.clockwise",
    words = "plugins", action = function()
        launcher.activity { title = "Update extensions" }
        local count, failed = 0, {}
        for _, folder in ipairs(launcher.list(own) or {}) do
            if launcher.info(folder.path .. "\\.git") then
                local result = launcher.execute { program = "git", arguments = { "pull", "--ff-only" }, folder = folder.path }
                count = count + 1
                if not result or result.code ~= 0 then failed[#failed + 1] = folder.name end
            end
        end
        launcher.activity { failed = #failed > 0,
            text = #failed > 0 and "Not updated: " .. table.concat(failed, ", ") or count .. " up to date" }
    end }

launcher.item { title = "Edit config.lua", subtitle = "The launcher's configuration", symbol = "curlybraces",
    words = "settings configuration lua", action = function()
        launcher.edit(launcher.dataFolder .. "\\config.lua")
    end }
