-- List everything Glint can do.
--
-- "?" lists everything the launcher can do, with the word that calls it. "? video" searches it.

-- One row for all the keys that do the same.
local function keys()
    local rows, known = {}, {}
    for _, key in ipairs(glint.keys()) do
        local shown = key.shortcut:gsub("%f[%w]%l", string.upper)
        local row = known[key.title]
        if row then
            row.subtitle = row.subtitle .. ", " .. shown
        else
            known[key.title] = { title = key.title, subtitle = shown, symbol = "keyboard" }
            rows[#rows + 1] = known[key.title]
        end
    end
    return rows
end

glint.query(function(query)
    local wanted = query:match("^%?%s*(.-)%s*$")
    if not wanted then return end
    wanted = wanted:lower()
    local rows, items = {}, {}
    for _, each in ipairs(glint.commands()) do
        if (each.title .. " " .. each.subtitle .. " " .. (each.keyword or "") .. " " .. each.extension):lower():find(wanted, 1, true) then
            local list = each.keyword and rows or items
            list[#list + 1] = { title = each.title, subtitle = each.subtitle, accessory = each.keyword,
                symbol = each.symbol ~= "" and each.symbol or "puzzlepiece.extension",
                query = each.keyword and each.keyword .. " " or each.title }
        end
    end
    table.sort(rows, function(a, b) return a.title < b.title end)
    for _, row in ipairs(items) do rows[#rows + 1] = row end
    for _, key in ipairs(keys()) do
        if (key.title .. key.subtitle):lower():find(wanted, 1, true) then rows[#rows + 1] = key end
    end
    return rows
end)
glint.item { title = "What Can It Do?", subtitle = "Everything the launcher knows; also by typing ?", symbol = "questionmark.circle",
    words = "help commands keys shortcuts", action = function() glint.openWith("?") end }
