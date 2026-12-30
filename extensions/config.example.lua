-- What config.lua can say. This file comes with Glint and is never run: copy what you want into your config.lua.

-- Every setting with its usual value or an example. Only what you write counts; glint.settings.width = 720 does the same
-- for a single one.
glint.settings = {
    hotkey = "alt+space",
    results = 8,              -- rows at most, 1 to 20
    glass = "static",         -- or "none"
    font = "JetBrainsMono NF", -- any installed font, by the name of its family
    tint = "#3050a073",       -- a color for the glass; the last two digits say how much of it
    appearance = "auto",      -- or "light", "dark"
    preview = "auto",         -- when it opens by itself; "always", or "key": only with F1, which opens and closes it at any time
    previewFiles = true,      -- with "auto", in lists of files
    previewText = false,      -- and in lists with a text or picture, such as the clipboard
    animations = true,        -- false: everything is in its place at once
    width = 680,              -- of the panel, 480 to 1000
    density = "normal",       -- or "compact", "large"
    radius = 14,              -- of the corners, 0 to 24
    highlight = "#4080ff99",  -- a color for the selected row
    blur = 0,                 -- of what is behind the panel, 0 to 100; this one and those below count with glass = "none"
    background = "#101014",
    text = "#ffffff",
    secondaryText = "#a0a0a8",
    highlightText = "#ffffff",
    border = "#ffffff20",
    remember = 0,             -- for how many seconds after closing the query is still there
    display = "main",         -- or "pointer", "active": where the pointer or the active window is
    position = 20,            -- how far down the panel is, in percent of the display's height, 5 to 50
    updates = true,           -- gets a newer version once a day at most, when the panel opens; you choose when to restart
    editor = "code",          -- otherwise the program Windows opens .lua files with
}

-- Short names for programs, addresses and files. They match while they are being typed.
glint.alias("vs", "Visual Studio")
glint.alias("wiki", "https://en.wikipedia.org", "Wikipedia")

-- More shortcuts that work everywhere, and what they type into the launcher. A space at the end calls the extension.
glint.hotkey("alt+v", "c ")
-- Or what they do without opening it: anything the launcher finds, by its title.
glint.hotkey("alt+shift+c", { run = "Pick Color from Screen" })
-- Or nothing, for one that an extension has:
glint.hotkey("alt+shift+x", false)
-- One thing that does several:
glint.item { title = "Start Work", action = function()
    glint.start("Visual Studio Code")
    glint.open("https://github.com")
end }

-- glint.settings can be read and written at any time, so a shortcut can do that too; nil takes back what was changed:
glint.item { title = "Glass on or off", hotkey = "alt+shift+p", action = function()
    glint.settings.glass = glint.settings.glass == "none" and "static" or "none"
end }

-- Something at a time of the launcher's own: "open", "close", "choose".
glint.on("open", function()
    glint.settings.tint = tonumber(os.date("%H")) >= 20 and "#a0502073" or nil
end)

-- Keys in the launcher, any of them: choose (Enter), actions, complete (Tab), back, leave (Escape), close, down, up,
-- page down, page up, recall (the query before), refresh, preview, mark (a file, for what is done with several), tasks, settings,
-- open 1 to open 9. The settings window lists them all, on its page Shortcuts.
glint.key("ctrl+l", "actions")
glint.key("f1", false)                             -- does nothing
glint.key("ctrl+g", { query = "g " })
glint.key("ctrl+t", { run = "Task Manager" })
glint.key("ctrl+d", { action = "Show in Folder" }) -- of the selected row

-- Commands of your own, as in an extension (glint.d.lua beside this file says what they can call).
glint.item { title = "Backup", symbol = "externaldrive", action = function() glint.run("C:/backup.cmd") end }
glint.command("hi", function(query) return { { title = "Hello " .. query } } end)

-- What an extension is told, or false to switch it off. The settings window lists what each one knows. "keywords" gives
-- the words that call it other ones.
glint.extension("youtube", { folder = "D:/Videos" })
glint.extension("currency", { keywords = { cc = "money" } })
glint.extension("cheat", false)