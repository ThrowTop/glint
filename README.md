<img src="docs/pictures/icon.png" width="96" alt="">

# Glint

An app launcher for Windows that looks and moves like macOS. Alt+Space opens it.

**[Download](../../releases/latest)** and run the installer. It needs no administrator, and running a newer one updates it.

To build it: `./dev.ps1 launch` builds and starts, `./dev.ps1 install` makes the installer and runs it. Its framework,
AppleUIKit, is not public yet, so for now only the owner can build it.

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
| Ctrl+J, Ctrl+K | Down and up |
| Ctrl+, | Settings |
| Ctrl+T | What is going on, such as downloads |
| Ctrl+G | Searches the web for what is typed, or for the text selected in the window before |
| Ctrl+R, Ctrl+Enter | Asks again, such as for another random number |

These are the usual ones. The page Shortcuts of the settings changes any of them and adds others, also some that work
everywhere in Windows.

## What to type

`?` lists everything, `? video` searches it. A few to begin with: `C:\` walks through folders, `f name` finds files, `c` is the
clipboard history, `12*7`, `10 km to mi`, `e heart`, `dl address` downloads a video, `git` shows the repositories, `doc vector`
the documentation, `play` the games, `theme` changes the look, "Left Half" moves the window in front.

Each is an extension in Lua and can be switched off in the settings (Ctrl+, then Extensions). `ext new name` begins one of your own;
`docs/extensions.md` says how they work.

Other programs and scripts can use Glint too, such as `glint.exe --query "c "` or `glint.exe --run "Left Half"`, and let
you choose from a list with `dir /b | glint.exe --pick`: see `docs/command-line.md`.

## config.lua

In the data folder (Settings, General, Open). Everything in it is optional:

```lua
glint.settings = { width = 740, density = "compact", remember = 30 }
glint.settings.background = "#101014"                            -- one alone; what is not written stays as it was
glint.alias("vs", "Visual Studio Code")
glint.key("ctrl+l", "actions")                                   -- any key of the panel; false turns one off
glint.hotkey("alt+v", "c ")                                      -- opens the clipboard history
glint.hotkey("ctrl+alt+left", { run = "Left Half" })             -- without opening the launcher
glint.hotkey("ctrl+alt+a", { run = "Act on Selected Files" })    -- those selected in Explorer
glint.extension("weather", { place = "Amsterdam" })
glint.extension("currency", { keywords = { cc = "money" } })         -- another word for a command
glint.item { title = "Start Work", action = function()
    glint.start("Visual Studio Code")
    glint.open("https://github.com")
end }
```

## License

Free to use, also at work, and to change and share, but not to sell: the PolyForm Noncommercial License with a few more permissions,
in [LICENSE.md](LICENSE.md). Extensions that you write can have any license.
