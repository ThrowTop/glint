-- "f name" finds files and folders by name on all drives. A word with a "\" has to be in the path.
-- Settings: folders = { "C:/custom", ... } to look only there.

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
        iconOf = file.path,
        symbol = file.folder and "folder" or "doc",
        accessory = age(file.time),
        preview = { file = file.path },
        action = function() launcher.open(file.path) end,
        actions = {
            { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                action = function() launcher.showFile(file.path) end },
            { title = "Copy Path", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
                action = function() launcher.copy(file.path) end },
            { title = "Open in Visual Studio Code", symbol = "chevron.left.forwardslash.chevron.right",
                shortcut = "ctrl+e", action = function() launcher.run("code", '"' .. file.path .. '"', true) end },
        },
    }
end

launcher.command("f", about, function(query)
    local rows = {}
    for i, file in ipairs(launcher.findFiles(query, 60, launcher.settings.folders)) do
        rows[i] = rowOf(file)
    end
    return rows
end)
