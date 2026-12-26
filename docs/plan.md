# Plan

Updated 2026-12-26. Numbers are in `measurements.md`.

## State

| Part | State |
| --- | --- |
| Index of programs and settings pages, with icons | Built |
| Search: matching, typing mistakes, history, pins, aliases | Built |
| Actions of a row | Built |
| `config.lua`, extensions, the `kill` extension, sums | Built |
| Shortcut, panel, glass | Next. AUI has what they need |

| Folder | Holds |
| --- | --- |
| `src/core` | What is found and in which order, and the files. Nothing of Windows |
| `src/platform` | What Windows is asked and told |
| `src/lua` | The configuration and the extensions |
| `src/app` | `Session`: the rows, actions and settings as the panel needs them. The panel only draws it |
| `extensions` | Come with the launcher; `launcher.d.lua` describes what they can call |

## Rows and actions

Enter does a row's first action; the right arrow, with the cursor at the end of the text, shows them all.

- A program: open, run as administrator (where Windows can), show in folder, copy path, keep on top.
- Keep on Top is for the query typed: that row then comes first for it, above what was chosen before. Several are possible,
  the latest first. With nothing typed it keeps a row on the empty panel.
- Settings pages and games have fewer; an extension names its own.

## Where things are kept

- `%LOCALAPPDATA%\launcher`: the index and icons, which can be read again, and `data-folder.txt`.
- The data folder: `config.lua`, `extensions`, history and pins. `%APPDATA%\launcher`, or any folder the owner chooses,
  also a synced one: `setDataFolder` copies the data there unless the folder already has some, and leaves the old one. It
  applies from the next start. The settings window is to offer it.
- If the chosen folder is not there, the launcher works and saves nothing, instead of beginning anew elsewhere.
- `config.lua` is the owner's to write; the launcher only makes the first one. It is read again on opening after a change.

## Shape

One program, not elevated, that starts with Windows and stays running.

| Part | Does |
| --- | --- |
| Shortcut | `RegisterHotKey`, Alt+Space as in Flow Launcher. Windows lets the program that gets the key take the focus. |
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

Measure from the key to the first picture on the screen, and set the limit from the first prototype.

## Glass

| Setting | How | State |
| --- | --- | --- |
| Static | The screen copied once on opening. Glass still bends and moves over it; a video behind it stands still. | First |
| None | A plain background. For the least work. | Easy, after static |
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
- Enter goes to the program if it already runs; with a modifier it starts another.
- Small typing mistakes still match: swapped, missing and extra letters. Built: one from four letters, two from eight,
  and only when nothing begins like the query.
- Manuals, websites and uninstallers that come with programs are below the programs. Built.

Used daily and therefore needed to replace Flow: programs, aliases, ending a program, settings pages, a small calculator.

## Next

1. The panel: adopt the `launcher` entry in AUI's `docs/aui-changes.md`, over `Session`: shortcut, static glass, rows with
   icons, the actions on the right arrow.
2. Measure opening, memory and wakeups while closed, against Flow Launcher.
3. Then: going to a program that already runs, a settings window, more extensions (web requests need an API first).

## Opening

1. The shortcut arrives. The panel is laid out already, with the last results or none.
2. The screen behind the panel is copied, on the graphics card, before the panel shows.
3. The first picture appears with its glass. Typing works from here; the opening animation runs on top of it.
4. Only then the index is read again, in the background. That finds new programs without watching any folder.

Measure from the key to the first picture on the screen, and set the limit from the first prototype.

## Glass

| Setting | How | State |
| --- | --- | --- |
| Static | The screen copied once on opening. Glass still bends and moves over it; a video behind it stands still. | First |
| None | A plain background. For the least work. | Easy, after static |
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
- Enter goes to the program if it already runs; with a modifier it starts another.
- Small typing mistakes still match: swapped, missing and extra letters. Built: one from four letters, two from eight,
  and only when nothing begins like the query.
- Manuals, websites and uninstallers that come with programs are below the programs. Built.

Used daily and therefore needed to replace Flow: programs, aliases, ending a program, settings pages, a small calculator.

## Next

1. AUI: the rows for `launcher` in its `docs/aui-notes.md`. The first two block the prototype's window; the third its glass.
2. Prototype: shortcut, panel with static glass, icons, over the index and search that exist. No Lua, no settings.
3. Measure opening, memory and wakeups while closed, against Flow Launcher.
4. Then: aliases, actions, extensions, settings.

## Open

- Windows' list has every program in `C:\custom\programs`, command-line tools too ("ps" finds PsExec first). Leave
  them, or put them lower?
- The name.
- Which monitor it opens on by default. `display` in `config.lua` has all three; now `main`, as Flow does for the owner.
- Over a game in exclusive full screen: whether to open at all.
- Whether to give up the graphics device while a game runs: less memory, but the next opening takes 100 ms longer.
