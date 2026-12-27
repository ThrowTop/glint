-- Change the text selected in another window, or paste without formatting.
--
-- "Capitals", "Small Letters" and "Sort Lines" change what is selected in the window before. "Paste as One Line" joins lines.

glint.item { title = "Paste Without Formatting", subtitle = "Only the text of what was copied", symbol = "doc.on.clipboard", words = "plain clean clipboard",
    action = function()
        local text = glint.clipboard()
        if text == "" then return glint.notify("There is no text on the clipboard") end
        glint.paste(text)
    end }

-- Lines broken by a PDF or a mail become a paragraph again.
glint.item { title = "Paste as One Line", subtitle = "Without the line breaks", symbol = "text.alignleft", words = "join lines pdf plain clipboard",
    action = function()
        local text = glint.clipboard():gsub("%-\r?\n(%l)", "%1"):gsub("%s*\r?\n%s*", " "):match("^%s*(.-)%s*$")
        if text == "" then return glint.notify("There is no text on the clipboard") end
        glint.paste(text)
    end }

local function change(title, words, how)
    glint.item { title = title, subtitle = "The text selected in the window before", symbol = "textformat", words = words, action = function()
        local text = glint.selectedText()
        if not text then return glint.notify("Nothing is selected") end
        glint.paste(how(text))
    end }
end
change("Capitals", "uppercase selected text", string.upper)
change("Small Letters", "lowercase selected text", string.lower)
change("Sort Lines", "selected text alphabetical", function(text)
    local lines = {}
    for line in (text:gsub("\r\n", "\n"):gsub("\n$", "") .. "\n"):gmatch("(.-)\n") do lines[#lines + 1] = line end
    table.sort(lines, function(a, b) return a:lower() < b:lower() end)
    return table.concat(lines, "\r\n") .. (text:sub(-1) == "\n" and "\r\n" or "")
end)
