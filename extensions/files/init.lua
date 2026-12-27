-- Find files and folders on all drives.
--
-- "f name" finds files and folders by name on all drives. A word with a "/" or "\" has to be in the path.

local about = {
    title = "Find File",
    subtitle = "Files and folders on this PC, by name",
    symbol = "doc",
    words = "search files folders explorer",
}

local function age(time)
    local days = math.floor((os.time() - time) / 86400)
    if days < 1 then return "today" end
    if days < 2 then return "yesterday" end
    if days < 60 then return days .. " days ago" end
    if days < 730 then return math.floor(days / 30) .. " months ago" end
    return math.floor(days / 365) .. " years ago"
end

local function rowOf(file)
    local folder, name = file.path:match("^(.*)\\([^\\]+)$")
    return {
        title = name or file.path,
        subtitle = folder,
        file = file.path,
        symbol = file.folder and "folder" or "doc",
        accessory = age(file.time),
        action = function() glint.open(file.path) end,
        actions = {
            { title = "Open in the Editor", symbol = "chevron.left.forwardslash.chevron.right",
                shortcut = "ctrl+e", action = function() glint.edit(file.path) end },
        },
    }
end

local folders = glint.option("folders", { title = "Only in", about = "Folders; everywhere when there are none", default = {} })

glint.command("f", about, function(query)
    local rows = {}
    for i, file in ipairs(glint.findFiles(query, 60, folders)) do
        rows[i] = rowOf(file)
    end
    return rows
end)
