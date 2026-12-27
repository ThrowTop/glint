-- Search and paste what was copied before.
--
-- "c" shows the texts and pictures that were copied, also before a restart. Enter pastes one. They stay on this PC, encrypted for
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

local function row(entry)
    local text, picture = entry.text, entry.image
    local line = picture and "Picture, " .. text or text:sub(1, 1000):gsub("^%s+", ""):gsub("%s+", " ")
    if line == "" then line = "Only spaces" end
    local address = not picture and #text < 4000 and text:match("^%s*(https?://%S+)%s*$")
    local actions = {
        { title = "Paste", symbol = "doc.on.clipboard", action = function()
            if glint.restoreClipboard(entry.id) then glint.paste() end
        end },
        { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter", action = function() glint.restoreClipboard(entry.id) end },
    }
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
        title = line:sub(1, 200),
        subtitle = picture and text,
        symbol = address and "link" or "doc.text",
        icon = picture,
        accessory = glint.age(entry.time),
        pinned = entry.pinned,
        content = picture and entry.width and { image = picture, width = entry.width, height = entry.height }
            or not picture and { text = line == "Only spaces" and line or text:sub(1, 20000) } or nil,
        preview = picture and { file = picture } or { text = text:sub(1, 20000), code = true },
        actions = actions,
    }
end

glint.command("c", about, function(query)
    local entries = glint.clipboardHistory(query)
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
    if #rows == 0 and query == "" then
        rows[1] = records and { title = "Nothing was copied yet", symbol = "clipboard" } or { title = "The clipboard history is off",
            subtitle = "Switch it on in the settings, at Extensions", symbol = "gear", action = function() glint.openSettings() end }
    end
    return rows
end)
