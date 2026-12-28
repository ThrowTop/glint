<div align="center">

<img src="docs/pictures/icon.png" width="112" alt="Glint icon">

# Glint

**Press Alt+Space, type a few letters, press Enter.**

An app launcher for Windows made of glass. Programs, files, clipboard, calculator, weather and 60 more, in one field.

[![Latest release](https://img.shields.io/github/v/release/ThrowTop/glint?style=for-the-badge&label=latest&color=5a62ff)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/ThrowTop/glint/total?style=for-the-badge&color=30a14e)](../../releases)
[![Windows 10 | 11](https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-6e7681?style=for-the-badge)](#install)
[![Released](https://img.shields.io/github/release-date/ThrowTop/glint?style=for-the-badge&label=released&color=6e7681)](../../releases/latest)

<a href="../../releases/latest"><img src="https://img.shields.io/badge/Download_for_Windows-5a62ff?style=for-the-badge&logo=windows&logoColor=white" height="44" alt="Download for Windows"></a>

<br><br>

<img src="docs/pictures/hero.webp" width="900" alt="Glint's glass panel floats over a desktop of blue and violet ribbons. Typing finds Visual Studio, converts 100 dollars to euros, shows the weather in Tokyo, takes a color apart and looks up the word glint: a short flash of light.">

<sub>The panel is Glint itself, filmed at three times its size and placed in a 3D scene. Answers from the web take as long as your connection.</sub>

</div>

## Why

<table>
<tr>
<td width="50%" valign="top">

### There before you let go of the key
12.8 ms from the shortcut to the first picture on the screen. You can type at once; the animation runs on top.

</td>
<td width="50%" valign="top">

### Real glass
It bends and blurs what is behind it, and moves like macOS. Prefer it plain? Glass and animations can be switched off.

</td>
</tr>
<tr>
<td valign="top">

### It learns
What you chose for "v" comes first the next time. Small typing mistakes still find it.

</td>
<td valign="top">

### Nothing to do, nothing used
Closed, it uses no processor time: no timers, no polling, no keyboard hook. No Electron, just C++.

</td>
</tr>
<tr>
<td valign="top">

### Finds files at once
Type `f` and a name: on all drives, with nothing indexing in the background.

</td>
<td valign="top">

### Yours to change
Every extension that comes with it is a short Lua file. Press **Modify** and make it yours.

</td>
</tr>
</table>

<sub>Measured on a Ryzen 7 7800X3D with an RTX 4070 SUPER: the median of 25 openings (the slowest took 16 ms), and 0 ms of processor time in 10 seconds closed. On a laptop with an i7-1260P it opens in 24 to 54 ms. It stays ready in memory, about 104 MB. NVIDIA's driver keeps a small thread of its own awake in every program that draws with the graphics card. [All measurements](docs/measurements.md)</sub>

## One field for everything

| Type | and get |
| --- | --- |
| `vis` | the program, or its window if it already runs |
| `12*7`, `10 km to mi`, `100 usd to eur` | the answer |
| `f report`, `C:\` | files on all drives, or a walk through folders |
| `c` | what you copied before: texts, pictures and files |
| `weather tokyo`, `time tokyo`, `cal` | the forecast, the time there, a calendar |
| `#5a62ff` | the color in every notation, or pick one from the screen |
| `sym arrow` | arrows, mathematics, Greek and other special characters |
| `git`, `doc vector`, `port 3000` | your repositories, the documentation, who uses that port |
| `kill`, `apps`, `startup` | end programs, uninstall them, or stop them from starting |
| `vol spotify 40`, `wgu` | the volume of one program, and updates for all of them |
| `dl` and an address | the video, downloaded |
| `Left Half`, `play` | the window in front moved to the left half, your games |
| `?`, `? video` | all the rest, or what there is about video |

## More than open

The right arrow shows what else can be done with a row: run as administrator, show in its folder, copy its path, keep it on top.

<div align="center">
<img src="docs/pictures/actions.webp" width="760" alt="The actions of Visual Studio in Glint's panel">
</div>

## Your look

Color and size of the glass, corners, density and font, with a sample beside the settings. Type `theme` to try one at once.
Prefer other emoji than those of Windows? Choose any emoji font file you have, in the settings under Appearance.

<div align="center">
<img src="docs/pictures/looks.webp" width="900" alt="The same search in four looks">
</div>

## Your own extension

`ext new greet` begins one, and what you save works the next time you open Glint:

```lua
-- "greet name" says hello.
glint.command("greet", { title = "Greet", symbol = "smiley" }, function(query)
    return {
        { title = "Hello " .. query, action = function() glint.copy("Hello " .. query) end },
    }
end)
```

Lists, tiles, previews, web requests, progress and settings of their own: [how they work](docs/extensions.md). Your editor gets completion for all of it. Any extension can be switched off in the settings.

## Install

1. Download the installer from the [latest release](../../releases/latest) and run it. No administrator rights needed; a newer one updates it.
2. Press **Alt+Space**. Another program has that shortcut? Choose another in the settings, **Ctrl+,**.

Glint is not signed yet, so Windows may show "Windows protected your PC": **More info**, then **Run anyway**.

Windows 10 or 11, x64.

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

## From scripts and other programs

`glint.exe --query "c "` opens it with something typed, `--run` does a command without opening the panel, and `--pick` lets a script ask
you to choose from a list: [the command line](docs/command-line.md).

## Goes well with

[beam](https://github.com/ThrowTop/beam) sends files straight to your other PC, and Glint can do it too: type `beam`. A setting of the extension puts it among the actions of every file.
[HyprWin](https://github.com/ThrowTop/hyprwin) moves and resizes windows with the Windows key held.

## Build it

`./dev.ps1 launch` builds and starts, `./dev.ps1 install` makes the installer and runs it. Its framework, AppleUIKit, is not public yet,
so for now only the owner can build it.

## License

Free to use, also at work, and to change and share, but not to sell: the PolyForm Noncommercial License with a few more permissions,
in [LICENSE.md](LICENSE.md). Extensions that you write can have any license.
