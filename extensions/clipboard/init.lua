-- Search and paste what was copied before.
--
-- "c" shows the texts, pictures and files that were copied, also before a restart. Enter pastes one, Shift+Enter
-- too and stays open for the next. Tab goes on to only the texts, the pictures or the files. Of files only their places are
-- kept, not what is in them. They stay on this PC, encrypted for
-- your Windows account. What a password manager marks as private is not kept.
--
-- The only extension that has Glint work while it is closed: it wakes when Windows says that something was copied. Without
-- "Keep what is copied", or with this extension switched off, it does not.

local records = glint.option("record", { title = "Keep what is copied", default = true })
local count = glint.option("count", { title = "Entries", about = "At most; pinned ones stay and do not count", default = 500,
    min = 50, max = 2000, step = 50 })
local size = glint.option("size", { title = "Size", about = "Megabytes at most, on the disk", default = 200, min = 20, max = 2000, step = 20 })
local pinnedFirst = glint.option("pinnedFirst", { title = "Pinned ones first", default = false })

if records then glint.recordClipboard(count, size) end

local about = {
    title = "Clipboard History",
    subtitle = "What was copied lately",
    symbol = "clipboard",
    words = "paste copied",
}

-- The folder and the name in it.
local function parts(path)
    local folder, name = path:match("^(.*)[\\/]([^\\/]+)[\\/]*$")
    if not folder then return "", path end
    return folder:match("^%a:$") and folder .. "\\" or folder, name
end

-- Of copied files: their names, and where they are.
local function named(files)
    local folder, name = parts(files[1])
    if #files == 1 then return name, folder end
    local names, same = { name }, true
    for i = 2, #files do
        local its, other = parts(files[i])
        same = same and its == folder
        if i <= 4 then names[i] = other end
    end
    local title = table.concat(names, ", ")
    if #files > #names then title = title .. " and " .. #files - #names .. " more" end
    return title, #files .. " files · " .. (same and folder or "several folders")
end

-- Puts it onto the clipboard, then does the rest.
local function restore(entry, title, next)
    local done, why = glint.restoreClipboard(entry.id)
    if done then
        if next then next() end
    elseif why == "missing" then
        glint.notify("Not found", title)
    end
end

local function row(entry)
    local text, picture, files = entry.text, entry.image, entry.files
    local title, place
    if files then title, place = named(files) end
    local line = title or picture and "Picture, " .. text or text:sub(1, 1000):gsub("^%s+", ""):gsub("%s+", " ")
    if line == "" then line = "Only spaces" end
    local address = not picture and not files and #text < 4000 and text:match("^%s*(https?://%S+)%s*$")
    local actions = {
        { title = "Paste", symbol = "doc.on.clipboard", again = true, action = function()
            restore(entry, title, glint.paste)
        end },
        { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = function() restore(entry, title) end },
    }
    if files then
        if #files == 1 then
            actions[#actions + 1] = { title = "Open", symbol = "arrow.up.forward.app", action = function() glint.open(files[1]) end }
        end
        actions[#actions + 1] = { title = "Show in Folder", symbol = "folder", shortcut = "ctrl+o",
            action = function() glint.showFile(files[1]) end }
        actions[#actions + 1] = { title = #files == 1 and "Copy Path" or "Copy Paths", symbol = "doc.on.doc", shortcut = "ctrl+shift+c",
            action = function() glint.copy((text:gsub("\n", "\r\n"))) end }
    end
    if address then
        actions[#actions + 1] = { title = "Open Address", symbol = "globe", shortcut = "ctrl+o",
            action = function() glint.open(address) end }
    end
    actions[#actions + 1] = { title = entry.pinned and "Unpin" or "Pin", symbol = entry.pinned and "pin.slash" or "pin",
        shortcut = "ctrl+p", keepOpen = true, action = function() glint.pinClipboard(entry.id, not entry.pinned) end }
    actions[#actions + 1] = { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true,
        action = function() glint.deleteClipboard(entry.id) end }
    actions[#actions + 1] = { title = "Remove All", symbol = "trash", confirm = "Pinned ones stay",
        action = function() glint.clearClipboard() end }
    return {
        title = files and title or line:sub(1, 200),
        subtitle = place or picture and text,
        symbol = address and "link" or files and "doc" or "doc.text",
        icon = picture,
        accessory = glint.age(entry.time),
        pinned = entry.pinned,
        content = files and { files = files } or picture and entry.width and { image = picture, width = entry.width, height = entry.height }
            or not picture and { text = line == "Only spaces" and line or text:sub(1, 20000) } or nil,
        preview = picture and { file = picture } or files and #files == 1 and { file = files[1] } or { text = text:sub(1, 20000), code = true },
        actions = actions,
    }
end

local kinds = { "all", "text", "pictures", "files" }
local choices = glint.choices { "All", "Text", "Pictures", "Files" }

glint.command("c", about, function(query)
    local entries = glint.clipboardHistory(query, kinds[choices.chosen])
    if not entries then
        return { { title = "The clipboard history cannot be read", subtitle = "Start a new one", symbol = "exclamationmark.triangle",
            confirm = "What was copied before is gone then", action = function() glint.clearClipboard() end } }
    end
    local rows, others = {}, {}
    for _, entry in ipairs(entries) do
        local list = (entry.pinned or not pinnedFirst) and rows or others
        list[#list + 1] = row(entry)
    end
    for _, other in ipairs(others) do rows[#rows + 1] = other end
    if #rows == 0 and query == "" and choices.chosen == 1 then
        rows[1] = records and { title = "Nothing was copied yet", symbol = "clipboard" } or { title = "The clipboard history is off",
            subtitle = "Switch it on in the settings, at Extensions", symbol = "gear", action = function() glint.openSettings() end }
    elseif #rows == 0 and choices.chosen > 1 then
        rows[1] = { title = "Nothing of this kind was copied", symbol = "clipboard" }
    end
    rows.choices = choices
    return rows
end)
