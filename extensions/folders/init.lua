-- A path walks through the folders: "C:\", "~\", "%appdata%\". Tab goes into a folder.

local function expand(text)
    text = text:gsub("/", "\\"):gsub("%%([%w_()]+)%%", function(name) return os.getenv(name) end)
    if text:sub(1, 1) == "~" then
        text = os.getenv("USERPROFILE") .. text:sub(2)
    end
    return text
end

launcher.query(function(query)
    local path = expand(query)
    if not path:match("^%a:\\") and not path:match("^\\\\[^\\]+\\[^\\]+\\") then
        return
    end
    local folder, wanted = path:match("^(.*\\)([^\\]*)$")
    local entries = launcher.list(folder)
    if not entries then
        return { { title = "No such folder", subtitle = folder, symbol = "questionmark.circle" } }
    end
    wanted = wanted:lower()
    local found = {}
    for _, entry in ipairs(entries) do
        local at = entry.name:lower():find(wanted, 1, true)
        if at then
            entry.order = (at == 1 and "0" or "1") .. (entry.folder and "0" or "1") .. entry.name:lower()
            found[#found + 1] = entry
        end
    end
    table.sort(found, function(a, b) return a.order < b.order end)
    local rows = {}
    if wanted == "" then
        rows[1] = { title = folder, subtitle = #entries .. " entries", iconOf = folder,
            action = function() launcher.open(folder) end }
    end
    for i = 1, math.min(#found, 200) do
        local entry = found[i]
        local open = function() launcher.open(entry.path) end
        local row = { title = entry.name, iconOf = entry.path, symbol = entry.folder and "folder" or "doc",
            preview = { file = entry.path }, actions = {} }
        if entry.folder then
            row.actions[1] = { title = "Go Into", symbol = "arrow.right", query = entry.path .. "\\" }
            row.actions[2] = { title = "Open", symbol = "folder", shortcut = "ctrl+enter", action = open }
        else
            row.actions[1] = { title = "Open", symbol = "arrow.up.forward.app", action = open }
            row.actions[2] = { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
                action = function() launcher.showFile(entry.path) end }
        end
        row.actions[3] = { title = "Copy Path", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
            action = function() launcher.copy(entry.path) end }
        rows[#rows + 1] = row
    end
    return rows
end)
