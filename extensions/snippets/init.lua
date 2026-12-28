-- Save and paste text you use often.
--
-- "s name" finds your snippets. Enter pastes one. To add one, copy its text and type "s" and a new name.
-- {date}, {time} and {clipboard} in a text are filled in.

local snippets = glint.load() or {}

local function filled(text)
    local values = { date = os.date("%Y-%m-%d"), time = os.date("%H:%M"), clipboard = glint.clipboard() }
    return (text:gsub("{(%l+)}", values))
end

local function keep(name, text)
    for i, other in ipairs(snippets) do
        if other.name == name then table.remove(snippets, i) break end
    end
    if text then table.insert(snippets, { name = name, text = text }) end
    table.sort(snippets, function(a, b) return a.name:lower() < b.name:lower() end)
    glint.save(snippets)
end

glint.command("s", { title = "Snippets", subtitle = "Texts to paste", symbol = "text.quote", words = "template" },
    function(query)
        local rows, known = {}, false
        for _, one in ipairs(snippets) do
            known = known or one.name == query
            if one.name:lower():find(query:lower(), 1, true) then
                rows[#rows + 1] = { title = one.name, subtitle = one.text:gsub("%s+", " "):sub(1, 200),
                    symbol = "text.quote", preview = one.text, actions = {
                        { title = "Paste", symbol = "doc.on.clipboard", again = true,
                            action = function() glint.paste(filled(one.text)) end },
                        { title = "Copy", symbol = "doc.on.doc", shortcut = "ctrl+enter",
                            action = function() glint.copy(filled(one.text)) end },
                        { title = "Remove", symbol = "trash", shortcut = "ctrl+delete", keepOpen = true,
                            action = function() keep(one.name) end },
                    } }
            end
        end
        local text = glint.clipboard()
        if query ~= "" and not known and text ~= "" then
            rows[#rows + 1] = { title = 'Save the Clipboard as "' .. query .. '"', symbol = "plus",
                subtitle = text:gsub("%s+", " "):sub(1, 200), preview = text, keepOpen = true, actionTitle = "Save",
                action = function() keep(query, text) end }
        elseif #rows == 0 then
            rows[1] = { title = "No snippets yet", subtitle = 'Copy a text, then type "s" and a name for it',
                symbol = "text.quote" }
        end
        return rows
    end)
