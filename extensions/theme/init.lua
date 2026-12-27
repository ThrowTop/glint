-- Try another look for Glint.
--
-- "theme" changes how the launcher looks: Enter tries one at once and leaves the panel open.
-- What config.lua sets stays as it is there.
-- Options: themes = { { "My Own", tint = "#20304073", highlight = "#40a0ff99", radius = 10, density = "compact", width = 720 } }

local themes = {
    { "Standard" },
    { "Compact", density = "compact", width = 620, radius = 10 },
    { "Large", density = "large", width = 800, radius = 20 },
    { "Blue", highlight = "#0a84ff99" },
    { "Midnight", appearance = "dark", tint = "#10183073", highlight = "#4060c099" },
    { "Forest", appearance = "dark", tint = "#10302073", highlight = "#30805099" },
    { "Sunset", appearance = "dark", tint = "#40202073", highlight = "#ff9f0a99" },
    { "Grape", appearance = "dark", tint = "#30184873", highlight = "#bf5af299" },
    { "Paper", appearance = "light", glass = "none", highlight = "#ff9f0a99", radius = 8 },
    { "Terminal", appearance = "dark", glass = "none", density = "compact", radius = 0, highlight = "#40ff7040", font = "Consolas",
        background = "#080c08", text = "#a0ffb0", secondaryText = "#50a060", border = "#205028" },
}
for _, own in ipairs(glint.options.themes or {}) do themes[#themes + 1] = own end
local names = { "appearance", "glass", "tint", "font", "width", "density", "radius", "highlight", "blur", "background", "text", "secondaryText",
    "highlightText", "border" }

glint.command("theme", { title = "Change Theme", subtitle = "Colors, size and corners of the launcher", symbol = "paintpalette", words = "look color appearance" },
    function(query)
        local rows = {}
        for _, theme in ipairs(themes) do
            if theme[1]:lower():find(query:lower(), 1, true) then
                local about = {}
                for _, name in ipairs(names) do
                    if theme[name] and not tostring(theme[name]):find("^#") then about[#about + 1] = name .. " " .. theme[name] end
                end
                rows[#rows + 1] = { title = theme[1], subtitle = table.concat(about, ", "), color = (theme.highlight or theme.tint or ""):sub(1, 7), symbol = "paintpalette",
                    actionTitle = "Use", keepOpen = true, action = function()
                        for _, name in ipairs(names) do glint.settings[name] = theme[name] end
                    end }
            end
        end
        return rows
    end)
