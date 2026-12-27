-- "theme" changes how the launcher looks: Enter tries one at once and leaves the panel open.
-- What config.lua sets stays as it is there.
-- Settings: themes = { { "My Own", tint = "#203040", highlight = "#40a0ff", radius = 10, density = "compact", width = 720 } }

local themes = {
    { "Standard" },
    { "Compact", density = "compact", width = 620, radius = 10 },
    { "Large", density = "large", width = 800, radius = 20 },
    { "Blue", highlight = "#0a84ff" },
    { "Midnight", appearance = "dark", tint = "#101830", highlight = "#4060c0" },
    { "Forest", appearance = "dark", tint = "#103020", highlight = "#308050" },
    { "Sunset", appearance = "dark", tint = "#402020", highlight = "#ff9f0a" },
    { "Grape", appearance = "dark", tint = "#301848", highlight = "#bf5af2" },
    { "Paper", appearance = "light", glass = "none", highlight = "#ff9f0a", radius = 8 },
    { "Terminal", appearance = "dark", glass = "none", density = "compact", radius = 0, highlight = "#308050", font = "Consolas" },
}
for _, own in ipairs(launcher.settings.themes or {}) do themes[#themes + 1] = own end
local names = { "appearance", "glass", "tint", "font", "width", "density", "radius", "highlight" }

launcher.command("theme", { title = "Change Theme", subtitle = "Colors, size and corners of the launcher", symbol = "paintpalette", words = "look color appearance" },
    function(query)
        local rows = {}
        for _, theme in ipairs(themes) do
            if theme[1]:lower():find(query:lower(), 1, true) then
                local about = {}
                for _, name in ipairs(names) do
                    if theme[name] and name ~= "highlight" and name ~= "tint" then about[#about + 1] = name .. " " .. theme[name] end
                end
                rows[#rows + 1] = { title = theme[1], subtitle = table.concat(about, ", "), color = theme.highlight or theme.tint, symbol = "paintpalette",
                    actionTitle = "Use", keepOpen = true, action = function()
                        for _, name in ipairs(names) do launcher.set(name, theme[name]) end
                    end }
            end
        end
        return rows
    end)
