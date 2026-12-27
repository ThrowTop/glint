# Plan

Updated 2026-12-27. Numbers are in `measurements.md`.

## State

Built: the index of programs and settings pages; search with history, pins and aliases; actions, pages of extensions, preview;
going to a program's window instead of starting it again; `config.lua`, the settings window, extensions; shortcut, tray icon,
Open at Login; static or no glass.

| Folder | Holds |
| --- | --- |
| `src/core` | What is found and in which order, and the files. Nothing of Windows |
| `src/platform` | What Windows is asked and told |
| `src/lua` | The configuration and the extensions |
| `src/app` | `Session`: the rows, actions and settings without the window. `PanelModel`: opening, keys, selection. `Panel` and `SettingsWindow`: the views |
| `tools/test-panel.ps1` | Pictures of the panel after given keys, and the time it takes to open |
| `extensions` | Come with the launcher; `launcher.d.lua` describes what they can call |

## Rows and actions

Enter does a row's first action; the right arrow, with the cursor at the end of the text, shows them all.

- A program: go to its window or open, open another, run as administrator (where Windows can), show in folder, copy path, keep on top.
- Keep on Top is for the query typed: that row then comes first for it, above what was chosen before. Several are possible,
  the latest first. With nothing typed it keeps a row on the empty panel.
- Settings pages and games have fewer; an extension names its own.

## Where things are kept

- `%LOCALAPPDATA%\launcher`: the index and icons, which can be read again, and `data-folder.txt`.
- The data folder: `config.lua`, `extensions`, history and pins. `%APPDATA%\launcher`, or any folder the owner chooses,
  also a synced one: `setDataFolder` copies the data there unless the folder already has some, and leaves the old one. It
  applies from the next start. The settings window offers it.
- If the chosen folder is not there, the launcher works and saves nothing, instead of beginning anew elsewhere.
- `config.lua` is the owner's to write; the launcher only makes the first one. It is read again on opening after a change.
- The settings window writes `settings.tsv` beside it. `config.lua` counts first, and what it sets is gray in the window.
- With the environment variable `LAUNCHER_DATA` another data folder is used, to try things without the owner's history.

## Shape

One program, not elevated, that starts with Windows and stays running.

| Part | Does |
| --- | --- |
| Shortcut | `RegisterHotKey`, Alt+Space as in Flow Launcher, on a thread that sleeps: AUI's main thread takes no window messages. Windows lets the program that gets the key take the focus. |
| Panel | An AUI window without a frame: search field, results, glass. Made at the start, then only shown and hidden. |
| Index | Start menu, Windows apps and settings pages, with their icons. Kept in memory and in a file for the next start. |
| Search | Matching and ranking, on the main thread: a few hundred items. |
| Extensions | LuaJIT on a thread of its own. |

It stays running because a new graphics device takes about 100 ms, too slow to make on opening.

## Opening

1. The shortcut arrives. The panel is laid out already, with the last results or none.
2. The screen behind the panel is copied, on the graphics card, before the panel shows.
3. The first picture appears with its glass. Typing works from here; the opening animation runs on top of it.
4. Only then the index is read again, in the background. That finds new programs without watching any folder.

Measured from asking for the panel to its first picture: about 10 ms. The start of it is `PanelModel::show`.

## Glass

| Setting | How | State |
| --- | --- | --- |
| Static | The screen copied once on opening. Glass still bends and moves over it; a video behind it stands still. | Built |
| None | A plain background. For the least work. | Built |
| Live | Copied up to 60 times a second while open. | Later |

Live has one problem: a copy of the screen contains the launcher too, so its glass would show itself. Windows can leave a
window out of copies (`WDA_EXCLUDEFROMCAPTURE`), but then OBS and screenshots miss it as well, which the owner rejects.
Ideas to try when live's turn comes, neither tested:

- Capture the windows behind the panel one by one (Windows.Graphics.Capture) and put them together ourselves.
- DWM's private shared visual of several windows, which is said to take a list of windows to leave out. It needs research
  first, and private functions can change with Windows.

## Better than Flow Launcher

- One alias matches while it is typed. Flow needs one shortcut for every prefix. Built.
- What was chosen for a query before comes first, recent choices counting more (half after two weeks). Built.
- Enter goes to the program if it already runs; the actions can start another. Built.
- Small typing mistakes still match: swapped, missing and extra letters. Built: one from four letters, two from eight,
  and only when nothing begins like the query.
- Manuals, websites and uninstallers that come with programs are below the programs. Built.

Used daily and therefore needed to replace Flow: programs, aliases, ending a program, settings pages, a small calculator.

## Next

1. The owner uses it daily in place of Flow Launcher, says what is missing or feels wrong, and which extensions can go.
2. An icon of its own for the program, and an installer or a fixed place to run from.
3. Aliases in the settings window. Themes, and keys of the panel, from Lua.

Not tested yet: run as administrator, other scalings than 100%.

## Opening

1. The shortcut arrives. The panel is laid out already, with the last results or none.
2. The screen behind the panel is copied, on the graphics card, before the panel shows.
3. The first picture appears with its glass. Typing works from here; the opening animation runs on top of it.
4. Only then the index is read again, in the background. That finds new programs without watching any folder.

Measured from asking for the panel to its first picture: about 10 ms. The start of it is `PanelModel::show`.

## Glass

| Setting | How | State |
| --- | --- | --- |
| Static | The screen copied once on opening. Glass still bends and moves over it; a video behind it stands still. | Built |
| None | A plain background. For the least work. | Built |
| Live | Copied up to 60 times a second while open. | Later |

Live has one problem: a copy of the screen contains the launcher too, so its glass would show itself. Windows can leave a
window out of copies (`WDA_EXCLUDEFROMCAPTURE`), but then OBS and screenshots miss it as well, which the owner rejects.
Ideas to try when live's turn comes, neither tested:

- Capture the windows behind the panel one by one (Windows.Graphics.Capture) and put them together ourselves.
- DWM's private shared visual of several windows, which is said to take a list of windows to leave out. It needs research
  first, and private functions can change with Windows.

## Better than Flow Launcher

- One alias matches while it is typed. Flow needs one shortcut for every prefix. Built.
- What was chosen for a query before comes first, recent choices counting more (half after two weeks). Built.
- Enter goes to the program if it already runs; the actions can start another. Built.
- Small typing mistakes still match: swapped, missing and extra letters. Built: one from four letters, two from eight,
  and only when nothing begins like the query.
- Manuals, websites and uninstallers that come with programs are below the programs. Built.

Used daily and therefore needed to replace Flow: programs, aliases, ending a program, settings pages, a small calculator.

## Next

1. The owner uses it daily in place of Flow Launcher and says what is missing or feels wrong.
2. Going to a program that already runs, with a modifier to start another.
3. A settings window, with the choice of the data folder. More extensions (web requests need an API first).
4. An icon of its own for the program.

Not tested yet: run as administrator, show in folder, copying, other scalings than 100%, the light appearance, `glass = "none"`.

## Open

- Windows' list has every program in `C:\custom\programs`, command-line tools too ("ps" finds PsExec first). Leave
  them, or put them lower?
- The name.
- Which monitor it opens on by default. `display` in `config.lua` has all three; now `main`, as Flow does for the owner.
- Over a game in exclusive full screen: whether to open at all.
- Whether to give up the graphics device while a game runs: less memory, but the next opening takes 100 ms longer.
