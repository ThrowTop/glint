<img src="docs/pictures/icon.png" width="96" alt="">

# Glint

An app launcher for Windows that looks and moves like macOS. Alt+Space opens it. Build and start: `./dev.ps1 launch`;
put it in its own place: `./dev.ps1 install`.

## Keys

| Key | Does |
| --- | --- |
| Enter | Goes to the program, or opens it |
| Right arrow, Tab | What else can be done with the row; a letter searches among it |
| Left arrow, Escape | Back |
| Ctrl+Space | Marks a file; Enter then shows what can be done with all marked ones |
| F1 | Preview |
| Up, in the empty field | What was typed before |
| Ctrl+1 to Ctrl+9 | Opens that row |
| Ctrl+P | Keeps a program on top for what is typed |
| Ctrl+, | Settings |

## What to type

`?` lists everything, `? video` searches it. A few to begin with: `C:\` walks through folders, `f name` finds files, `c` is the
clipboard history, `12*7`, `10 km to mi`, `e heart`, `dl address` downloads a video, `git` shows the repositories, `doc vector`
the documentation, `play` the games, `theme` changes the look, "Left Half" moves the window in front.

Each is an extension in Lua and can be switched off in the settings (Ctrl+, then Extensions). `ext new name` begins one of your own;
`docs/extensions.md` says how they work.

## config.lua

In the data folder (Settings, General, Open). Everything in it is optional:

```lua
launcher.settings { width = 740, density = "compact", remember = 30 }
launcher.alias("vs", "Visual Studio Code")
launcher.key("ctrl+l", "actions")
launcher.hotkey("alt+v", "c ")                                      -- opens the clipboard history
launcher.hotkey("ctrl+alt+left", { run = "Left Half" })             -- without opening the launcher
launcher.hotkey("ctrl+alt+a", { run = "Act on Selected Files" })    -- those selected in Explorer
launcher.extension("weather", { place = "Amsterdam" })
launcher.item { title = "Start Work", action = function()
    launcher.start("Visual Studio Code")
    launcher.open("https://github.com")
end }
```
