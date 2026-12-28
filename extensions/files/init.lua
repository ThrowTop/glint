-- Find files and folders on all drives.
--
-- "f name" finds files and folders by name on all drives. A word with a "/" or "\" has to be in the path. Files
-- opened before come first. Tab goes on to only files, only folders, or those opened lately, as Windows remembers them. With the setting for it the normal search has the best few too, from three letters on.
--
-- Those come in below the programs, but above programs that match only badly. The names of all files are then read for
-- everything that is typed, about 25 MB for 400,000 files while the panel is open.

local about = {
    title = "Find File",
    subtitle = "Files and folders on this PC, by name",
    symbol = "doc",
    words = "search files folders explorer recent last",
}

local function rowOf(file)
    local folder, name = file.path:match("^(.*)\\([^\\]+)$")
    return {
        title = name or file.path,
        subtitle = folder,
        file = file.path,
        learn = true,
        symbol = file.folder and "folder" or "doc",
        accessory = glint.age(file.time),
        action = function() glint.open(file.path) end,
        actions = {
            { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right",
                shortcut = "ctrl+e", action = function() glint.edit(file.path) end },
        },
    }
end

local folders = glint.option("folders", { title = "Only in", about = "Folders; everywhere when there are none", default = {} })

local kinds = { "all", "files", "folders", "recent" }
local choices = glint.choices { "All", "Files", "Folders", "Recent" }

-- Windows keeps a shortcut to each thing that was opened.
local function recent(query)
    local found = {}
    for _, file in ipairs(glint.list(glint.userFolder("home") .. "\\AppData\\Roaming\\Microsoft\\Windows\\Recent") or {}) do
        local name = file.name:match("^(.*)%.lnk$")
        -- Addresses of apps are kept there too.
        if name and not name:match("^ms%-") and name:lower():find(query:lower(), 1, true) then
            found[#found + 1] = { name = name, path = file.path, time = file.time }
        end
    end
    table.sort(found, function(a, b) return a.time > b.time end)
    local rows = {}
    for i = 1, math.min(#found, 60) do
        local file = found[i]
        rows[i] = { title = file.name, file = file.path, accessory = glint.age(file.time), action = function() glint.open(file.path) end }
    end
    return rows
end

glint.command("f", about, function(query)
    local rows = kinds[choices.chosen] == "recent" and recent(query) or {}
    rows.choices = choices
    for i, file in ipairs(kinds[choices.chosen] == "recent" and {} or glint.findFiles(query, 60, folders, kinds[choices.chosen])) do
        rows[i] = rowOf(file)
    end
    if #rows == 0 then rows[1] = { title = "Nothing has this name", symbol = "magnifyingglass" } end
    return rows
end)

local below = glint.option("below", { title = "Files in the normal search", about = "The best ones below the programs, without \"f\"; about 25 MB more memory for 400,000 files while the panel is open", default = false })
-- What belongs to programs, not to people.
local parts = { lnk = true, url = true, exe = true, dll = true, obj = true, o = true, lib = true, pdb = true, ilk = true, tmp = true, log = true }

if below then
    glint.query(function(query)
        if #query < 3 or query:find("[\\/:]") then return end
        glint.wait(0.12) -- until typing pauses
        local first = query:lower():match("%S+")
        local rows = {}
        for _, file in ipairs(glint.findFiles(query, 30, folders)) do
            local name = file.path:match("[^\\]+$") or ""
            local ending = name:lower():match("%.(%w+)$")
            -- Only where a word begins with it; "f" finds the others.
            local at = name:lower():find(first, 1, true)
            if at and (at == 1 or not name:sub(at - 1, at - 1):match("%w")) and not parts[ending] then
                rows[#rows + 1] = rowOf(file)
                rows[#rows].preview = false
                if #rows == 4 then break end
            end
        end
        return rows
    end, { files = true })
end
