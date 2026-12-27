-- Make, install and edit extensions: "ext new name", "ext someone/something".
--
-- "ext" manages extensions: "ext new name" begins one, "ext https://github.com/someone/something" installs one with git.
-- What is installed can do anything your programs can, so look at it first.

local own = glint.dataFolder .. "\\extensions"
local bundled = glint.folder:match("^(.*)[\\/]")

local template = [=[
-- What it does, in a few words. The settings show this, with links: [Glint](https://github.com/ThrowTop/glint).

glint.command("%s", { title = "%s", subtitle = "What it does", symbol = "star" }, function(query)
    return {
        {
            title = "Hello " .. query,
            subtitle = "Enter copies it",
            symbol = "smiley",
            action = function() glint.copy("Hello " .. query) end,
        },
    }
end)
]=]

local function about(folder)
    local content = glint.readFile(folder .. "\\init.lua")
    if not content then return end
    local first = content:match("^%-%-+%s*([^\r\n]+)")
    return first and first:gsub("%[(.-)%]%(.-%)", "%1") or ""
end

-- "files (f)": the name with the words that call it.
local function titled(name)
    local words = {}
    for _, each in ipairs(glint.commands()) do
        if each.extension == name and each.keyword then words[#words + 1] = each.keyword end
    end
    return #words > 0 and name .. " (" .. table.concat(words, ", ") .. ")" or name
end

-- With the data folder open, the editor finds its .luarc.json and knows what the launcher offers.
local function edit(folder) glint.edit { glint.dataFolder, folder .. "\\init.lua" } end

local function new(name)
    return function()
        local folder = own .. "\\" .. name
        glint.makeFolder(folder)
        glint.writeFile(folder .. "\\init.lua", template:format(name, name, name:sub(1, 1):upper() .. name:sub(2)))

        edit(folder)
        glint.notify("New extension: " .. name, "It is there the next time the launcher opens, as every change you make.")
    end
end

local function git(arguments, title, folder)
    glint.activity { title = title }
    local result, problem = glint.execute { program = "git", arguments = arguments, folder = folder }
    local good = result and result.code == 0
    glint.activity { text = good and result.output:match("([^\r\n]+)%s*$") or good and "Done"
        or problem or result.errors:match("([^\r\n]+)%s*$"), failed = not good }
    return good
end

local function install(address, name)
    return function()
        glint.makeFolder(own)
        if not git({ "clone", "--depth", "1", "--", address, own .. "\\" .. name }, "Install " .. name) then return end
        if about(own .. "\\" .. name) then
            glint.notify("Installed " .. name, "It is there the next time the launcher opens.")
        else
            glint.notify(name .. " is no extension of Glint", "It has no init.lua. It stays in " .. own)
        end
    end
end

local function copyFolder(from, to)
    glint.makeFolder(to)
    for _, file in ipairs(glint.list(from) or {}) do
        local target = to .. "\\" .. file.name
        if file.folder then
            copyFolder(file.path, target)
        else
            local content = glint.readFile(file.path)
            if content then glint.writeFile(target, content) end
        end
    end
end

local function modify(name)
    return function()
        copyFolder(bundled .. "\\" .. name, own .. "\\" .. name)
        edit(own .. "\\" .. name)
    end
end

glint.command("ext", { title = "Extensions", subtitle = "Make, install and change them", symbol = "puzzlepiece.extension",
    words = "plugins install lua" }, function(query)
    local address = query:match("^https?://%S+$") or (query:match("^[%w%-]+/[%w%-_.]+$") and "https://github.com/" .. query)
    if address then
        local name = address:gsub("/+$", ""):gsub("%.git$", ""):match("([^/]+)$")
        if glint.info(own .. "\\" .. name) then
            return { { title = name .. " is installed already", symbol = "checkmark" } }
        end
        return { { title = "Install " .. name, subtitle = address, symbol = "square.and.arrow.down", actionTitle = "Install",
            action = install(address, name), actions = { { title = "Look at It First", symbol = "globe", shortcut = "ctrl+o",
                action = function() glint.open(address) end } } } }
    end
    local wanted = query:match("^new%s+(.*)$")
    if wanted then
        local name = wanted:lower():gsub("[^%w]+", "")
        if name == "" then return { { title = "Type its name", symbol = "plus" } } end
        if glint.info(own .. "\\" .. name) then return { { title = name .. " exists already", symbol = "checkmark" } } end
        return { { title = "New Extension: " .. name, subtitle = own .. "\\" .. name, symbol = "plus", actionTitle = "Make",
            action = new(name) } }
    end

    local rows, yours = {}, {}
    query = query:lower()
    for _, folder in ipairs(glint.list(own) or {}) do
        local says = folder.folder and about(folder.path)
        if says then
            yours[folder.name] = true
            local title = titled(folder.name)
            if (title .. says):lower():find(query, 1, true) then
                local row = { title = title, subtitle = says, symbol = "puzzlepiece.extension", accessory = "yours",
                    preview = { file = folder.path .. "\\init.lua" },
                    actions = {
                        { title = "Edit", symbol = "pencil", action = function() edit(folder.path) end },
                        { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                            action = function() glint.open(folder.path) end },
                        { title = glint.info(bundled .. "\\" .. folder.name .. "\\init.lua") and "Revert to Original" or "Remove", symbol = "trash", action = function() glint.recycle(folder.path) end },
                    } }
                if glint.info(folder.path .. "\\.git") then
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
    for _, folder in ipairs(glint.list(bundled) or {}) do
        local says = folder.folder and not yours[folder.name] and about(folder.path)
        local title = says and titled(folder.name)
        if says and (title .. says):lower():find(query, 1, true) then
            rows[#rows + 1] = { title = title, subtitle = says, symbol = "puzzlepiece.extension",
                preview = { file = folder.path .. "\\init.lua" }, actions = {
                { title = "Modify", symbol = "pencil", action = modify(folder.name) },
                { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                    action = function() glint.open(folder.path) end },
            } }
        end
    end
    return rows
end)

glint.item { title = "Update Extensions", subtitle = "Those installed with git", symbol = "arrow.clockwise",
    words = "plugins", action = function()
        glint.activity { title = "Update extensions" }
        local count, failed = 0, {}
        for _, folder in ipairs(glint.list(own) or {}) do
            if glint.info(folder.path .. "\\.git") then
                local result = glint.execute { program = "git", arguments = { "pull", "--ff-only" }, folder = folder.path }
                count = count + 1
                if not result or result.code ~= 0 then failed[#failed + 1] = folder.name end
            end
        end
        glint.activity { failed = #failed > 0,
            text = #failed > 0 and "Not updated: " .. table.concat(failed, ", ") or count .. " up to date" }
    end }

glint.item { title = "Edit config.lua", subtitle = "The launcher's configuration", symbol = "curlybraces",
    words = "settings configuration lua", action = function()
        glint.edit { glint.dataFolder, glint.dataFolder .. "\\config.lua" }
    end }
