-- "?" lists everything the launcher can do, with the word that calls it. "? video" searches it.

local keys = {
    { "Right arrow or Tab", "What else can be done with a row" }, { "Left arrow or Escape", "Back" },
    { "Ctrl+1 to Ctrl+9", "Opens that row" }, { "Ctrl+J, Ctrl+K", "Down and up" }, { "F1", "Shows or hides the preview" },
    { "Up arrow in an empty field", "What was typed before" }, { "Ctrl+P", "Keeps a program on top for what is typed" },
    { "Ctrl+Space", "Marks a file; Enter then shows what can be done with all of them" },
    { "Ctrl+,", "Settings" },
}

launcher.query(function(query)
    local wanted = query:match("^%?%s*(.-)%s*$")
    if not wanted then return end
    wanted = wanted:lower()
    local rows, items = {}, {}
    for _, each in ipairs(launcher.commands()) do
        if (each.title .. " " .. each.subtitle .. " " .. (each.keyword or "") .. " " .. each.extension):lower():find(wanted, 1, true) then
            local list = each.keyword and rows or items
            list[#list + 1] = { title = each.title, subtitle = each.subtitle, accessory = each.keyword,
                symbol = each.symbol ~= "" and each.symbol or "puzzlepiece.extension",
                query = each.keyword and each.keyword .. " " or each.title }
        end
    end
    table.sort(rows, function(a, b) return a.title < b.title end)
    for _, row in ipairs(items) do rows[#rows + 1] = row end
    for _, key in ipairs(keys) do
        if (key[1] .. key[2]):lower():find(wanted, 1, true) then
            rows[#rows + 1] = { title = key[2], subtitle = key[1], symbol = "keyboard" }
        end
    end
    return rows
end)
launcher.item { title = "What Can It Do?", subtitle = "Everything the launcher knows; also by typing ?", symbol = "questionmark.circle",
    words = "help commands keys shortcuts", action = function() launcher.openWith("?") end }
