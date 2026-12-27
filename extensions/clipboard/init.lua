-- Search and paste from Windows' clipboard history.
--
-- "c" shows the clipboard history that Windows keeps (Win+V). Enter pastes an entry.

local about = {
    title = "Clipboard History",
    subtitle = "What was copied lately",
    symbol = "clipboard",
    words = "paste copied",
}

local function age(time)
    local seconds = os.time() - time
    if seconds < 60 then return "now" end
    if seconds < 3600 then return math.floor(seconds / 60) .. " min" end
    if seconds < 86400 then return math.floor(seconds / 3600) .. " h" end
    return math.floor(seconds / 86400) .. " d"
end

glint.command("c", about, function(query)
    local entries = glint.clipboardHistory()
    if not entries then
        return { {
            title = "Windows keeps no clipboard history",
            subtitle = "Switch it on in its settings",
            symbol = "gear",
            action = function() glint.open("ms-settings:clipboard") end,
        } }
    end
    query = query:lower()
    local rows = {}
    for _, entry in ipairs(entries) do
        local text = entry.text or "Picture"
        if text:lower():find(query, 1, true) then
            local line = text:gsub("^%s+", ""):gsub("%s+", " ")
            if line == "" then line = "Only spaces" end
            rows[#rows + 1] = {
                title = line:sub(1, 200),
                symbol = entry.text and (text:match("^https?://") and "link" or "doc.text") or "photo",
                accessory = age(entry.time),
                preview = entry.text and { text = text, code = true } or { file = entry.image },
                actions = {
                    { title = "Paste", symbol = "doc.on.clipboard", action = function()
                        if glint.restoreClipboard(entry.id) then glint.paste() end
                    end },
                    { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter",
                        action = function() glint.restoreClipboard(entry.id) end },
                    { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true,
                        action = function() glint.deleteClipboard(entry.id) end },
                },
            }
            if text:match("^https?://%S+$") then
                table.insert(rows[#rows].actions, 2, { title = "Open Address", symbol = "globe", shortcut = "ctrl+o",
                    action = function() glint.open(text) end })
            end
        end
    end
    return rows
end)
