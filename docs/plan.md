# Plan

Updated 2026-12-27. Numbers are in `measurements.md`.

## State

Built: the index of programs and settings pages; search with history, pins and aliases; actions, pages of extensions, preview;
going to a program's window instead of starting it again; `config.lua`, the settings window, extensions; shortcut, tray icon,
Open at Login; static or no glass; animations or none; tiles; height on the screen, width, density, corners, colors and font of the panel.

| Folder | Holds |
| --- | --- |
| `src/core` | What is found and in which order, and the files. Nothing of Windows |
| `src/platform` | What Windows is asked and told |
| `src/lua` | The configuration and the extensions |
| `src/app` | `Session`: the rows, actions and settings without the window. `PanelModel`: opening, keys, selection. `Panel` and `SettingsWindow`: the views |
| `tools/test-panel.ps1` | Pictures of the panel after given keys, and the time it takes to open |
| `extensions` | Come with the launcher; `glint.d.lua` describes what they can call |

## Rows and actions

Enter does a row's first action; the right arrow, with the cursor at the end of the text, shows them all.

- A program: go to its window or open, open another, run as administrator (where Windows can), show in folder, copy path, keep on top.
- What Windows opens is asked for on a thread of its own, and nothing waits for it, because the panel goes from the screen only when the
  window's thread is done (`openItem`). A failure beeps, and the history takes it once it has worked. Lua and `--run` are told
  what came of it within 100 ms, after which it counts as done.
- Keep on Top is for the query typed: that row then comes first for it, above what was chosen before. Several are possible,
  the latest first. With nothing typed it keeps a row on the empty panel.
- A command or item of an extension: use it, its settings (the window opens at that extension), keep on top.
- Settings pages and games have fewer; an extension names its own, and `fileActions` adds some for files.
- Up in the empty field brings back what was typed before, as in a shell. With `remember` a query stays for some seconds.
- Typing always goes to the text field: whoever asks for the panel, it comes to the front and the field gets the focus (AUI's own
  focus outlasts closing, so it is given anew each time). A shortcut closes an open panel only while that has the focus, otherwise
  it gives it the focus. `tools/test-focus.ps1` tries it on the real desktop.
- `glint.hotkey` in `config.lua` opens the launcher with a query, or with `run` does something without opening it.
- Every key can be changed, in the settings (Shortcuts) or with `glint.key`: `usualKeys` in `src/core/config.h` has the usual
  ones. The owner's come first, then the selected row's actions, the usual ones, and what extensions ask for (`key`, `hotkey`).
- `glint.settings` in Lua reads and writes every setting, and only what is written changes. An extension's own options are
  `glint.options`, and those made with `glint.option` have a control in the settings.
- Pointing selects a row but never scrolls; keys do. Nothing in a row may move when another one is selected.
- What is going on (a download, a transfer) shows as pills above the panel, three at most. They are part of the panel's window,
  so they show only while it is open.
- Before them stand those that extensions show all the time (`glint.pill`): the host's thread asks for them, only while the panel is open.
  `media` has one of what plays; a click on it goes to the player. Paused for two minutes, it is gone at the next opening, not before (owner).
- With glass there are two colors, the tint and the selected row's; without it also the background, the texts and the border.

## Where things are kept

- `%LOCALAPPDATA%\glint`: the index and icons, which can be read again, and `data-folder.txt`.
- The data folder: `config.lua`, `extensions`, history and pins. `%APPDATA%\glint`, or any folder the owner chooses,
  also a synced one: `setDataFolder` copies the data there unless the folder already has some, and leaves the old one. The
  settings window offers it, and goes on with the new folder at once. Its export is a zip that can be unpacked and chosen.
- If the chosen folder is not there, the launcher works and saves nothing, instead of beginning anew elsewhere.
- `.luarc.json` in it tells an editor what `glint` has, for `config.lua` and all extensions; it is written at each start, unless
  somebody changed it. Glint therefore opens that folder in the editor, together with the file.
- `config.lua` is the owner's to write; the launcher only makes the first one, nearly empty, so nothing in it gets old. It is read again on opening after a change.
- All that it can say is in `extensions/config.example.lua`, which comes with each version, is opened from the settings and never run. A test
  runs it and looks that no setting is missing.
- The page Appearance has a sample of the panel (`PanelSample`) above the settings, drawn with the panel's own views (`RowView`, `Surface`).
- Files open in the editor of `editor` in `config.lua`, or else in the program Windows has for .lua files (`openInEditor`).
- The settings window writes `settings.lua` beside it, with the calls of `config.lua` and every setting (owner), so
  lines can be copied over. A usual value in it is no choice (`loadChoices`). At the start it is written when a setting is missing in it. `config.lua` counts first, and what it sets is gray in the window. An edit of `settings.lua` counts
  too, until the window writes the file again.
- What was copied is in `%LOCALAPPDATA%\glint\clipboard`, never in the data folder, which can be synced, nor in its export. Encrypted for the
  user (DPAPI): an index with short texts, and a file for each picture and long text. Nothing is kept of what a program marks as private.
- The log is `%LOCALAPPDATA%\glint\glint.log` (`src/core/log.h`; a trial has its own), 1 MB and the one before it as `glint.old.log`: errors and
  prints of extensions, mistakes in `config.lua`, what did not open or start, and AUI's messages (`AuiLog`). The page Log of the settings shows
  this run's. It is written only when something happens. Nobody's queries or commands are put there by Glint itself.
- With the environment variable `GLINT_DATA` another data folder is used, to try things without the owner's history.

## Shape

One program, not elevated, that starts with Windows and stays running.

| Part | Does |
| --- | --- |
| Shortcut | `RegisterHotKey`, Alt+Space as in Flow Launcher, on a thread that sleeps: AUI's main thread takes no window messages. Windows lets the program that gets the key take the focus. |
| Environment | A hidden top-level window on the shortcut's thread hears that variables such as PATH have changed (message-only windows do not) and takes Windows' own over, about 2 ms. What Glint was given besides them stays (`windows_environment.cpp`). |
| Panel | An AUI window without a frame: search field, results, glass. Made at the start, then only shown and hidden. |
| Index | Start menu, Windows apps and settings pages, with their icons. Kept in memory and in a file for the next start. |
| Icons of files | While the panel is closed only the 64 small ones used last stay in memory (`src/app/pictures.cpp`); the others are read again when their row is shown. |
| Rows | A list builds only those near the ones in sight, 17 to 29 with 8 of them shown, and only their icons are read. A waiting icon whose row is gone or far away by the next picture of the panel is given up, and read when it comes near again (`Pictures::end`). |
| File names | One file for each drive in the cache folder, written after an answer. Read only when files are searched (`f`), never by the normal search unless the setting `below` of `files` is on (owner: off), together with NTFS' own journal, which names the folders that changed since; only those are read again. Without a journal (not NTFS) everything is read each time. In memory a name takes about 65 bytes, in UTF-8, with its lower-case form only when that differs. Files not written for 30 days go, and more than 3 million names are not saved. |
| Pills | What extensions work on, above the panel, and what has ended until the panel closes. A click or `open = true` opens one over the panel, with its `details`; Escape closes it. The list (Ctrl+T) keeps the last 20. |
| Preview | Opens by its key, in lists of files (or text, a setting) or always. Never by itself in the normal search. Its key counts until the panel closes. |
| Search | Matching and ranking, on the main thread: a few hundred items. |
| Extensions | LuaJIT on a thread of its own. |
| Clipboard history | A thread that sleeps until Windows tells of a copy; it exists only while the extension `clipboard` asks for it (`windows_clipboard.h`). Texts and pictures without formatting; copied files as their paths only, pasted as real files (a copy, also when they were cut). In memory only while it is looked at. Usual limits: 500 entries and 200 MB, pinned ones not counted. About 25 ms for a copy with 500 entries, 120 ms for a picture of 3840 x 2160. A trial (`GLINT_DATA`) neither records nor writes the clipboard. |
| Long paths | Lose whole folders from their middle: `C:\custom\media…05_E.png`. The last part stays whole and is cut itself only when it alone has no room (`shown_path.h`). `ViewThatFits` takes the first that fits. In titles, subtitles and copied texts that are one path. |
| Dictionary | `extensions/define`: a word list of its own, so each letter gives rows and nothing typed leaves the PC. Made by `tools/define/make.py` (the downloads are named in it) from Open English WordNet 2026 (CC BY 4.0 and the WordNet license) in the order of Google Books' fiction since 1980 (CC BY 3.0); the small words that WordNet lacks are ours (`small-words.txt`). 12.3 MB installed, 3.7 MB of the installer. Read with the first letter, dropped when the panel closes. Hardly any names of places. The word lists are most of the lines of this repository; `.gitattributes` keeps them out of diffs and counts. Not an online dictionary instead: it would answer later than each letter and send what is typed. Wiktionary opens in the browser for a word only when chosen. WordNet's pronunciations are left out, because their source and license are not said. |
| Rows with `content` | As high as their text or picture needs. AUI's layout measures them and tells the model before the frame is shown (`measuredRow`), for the highlight, the Page keys and the panel's height. Pictures are read for rows in sight only, off the main thread at the size they are shown, the last 64 kept until the panel closes. Whether files are still there is asked for rows in sight, on one thread for each drive or server (`row_files.h`), so a dead one holds up only its own. |
| Command line | For other programs (`command-line.md`). A second `glint.exe` hands over by `WM_COPYDATA` and ends (`windows_command.cpp`); `--run` waits for the answer and starts a Glint if none runs. `--pick` reads and checks its list itself and hands over what is to be seen; the running one answers with a place only (`Session::pick`, a page in place of the search). It waits for the asking process only while the list is open. What opens the panel has to bring it to the front: the program that asks can have no right to the foreground to pass on, and the panel would stay behind without the focus, or close itself. So Glint moves the mouse by nothing just before (`earnForeground`), whenever the panel is asked for. |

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
| None | A plain background, or with `blur` what is behind it, blurred (AUI's `Material`). | Built |
| Live | Copied up to 60 times a second while open. | Later |

Live has one problem: a copy of the screen contains the launcher too, so its glass would show itself. Windows can leave a
window out of copies (`WDA_EXCLUDEFROMCAPTURE`), but then OBS and screenshots miss it as well, which the owner rejects.
Ideas to try when live's turn comes, neither tested:

- Capture the windows behind the panel one by one (Windows.Graphics.Capture) and put them together ourselves.
- DWM's private shared visual of several windows, which is said to take a list of windows to leave out. It needs research
  first, and private functions can change with Windows.

## Better than Flow Launcher

- Order: kept on top, chosen for this query before, programs and commands that match well, programs that match badly (mistyped, the
  middle of a word), the rest. With files in the normal search (a setting, off) those whose name begins like the query come before the
  bad ones, which wait for them, half a second at most, so
  nothing on the screen moves; until then the rows before stay, and any key but text shows them at once. Built.
- Files learn as programs do: opened by `f` or the search, they come first among files. Built.
- One alias matches while it is typed. Flow needs one shortcut for every prefix. Built.
- What was chosen for a query before comes first, recent choices counting more (half after two weeks). Built.
- Enter goes to the program if it already runs; the actions can start another. Built.
- Small typing mistakes still match: swapped, missing and extra letters. Built: one from four letters, two from eight,
  and only when nothing begins like the query.
- The old Control Panel's pages and dialogs are found too, with the Control Panel's icon. One that has a settings page
  of the same name is an action of that (Ctrl+Enter) and no row of its own. Those that only open a page of the settings are left out. Built (`control_panel.cpp`).
- `apps` lists what is installed, the latest first with its date, or the largest first, to uninstall it, open its folder or copy its path; "Uninstall…" of any program goes there with
  its name. Glint asks once, because some uninstallers begin at once. Built.
- Manuals, websites and uninstallers that come with programs are below the programs. Built.

Used daily and therefore needed to replace Flow: programs, aliases, ending a program, settings pages, a small calculator.

## Releases

- Inno Setup 7 (`installer/glint.iss`), for the user only, in `%LOCALAPPDATA%\Programs\Glint`. It stops the installed copy, not a
  build from here, and starts the new one. Open at login is offered the first time only; later the settings say it.
- `.github/workflows/release.yml`, started by hand, builds the version of `CMakeLists.txt` and publishes it here; there is no
  repository for releases. It takes AUI at the commit in `aui.rev`, which `dev.ps1` writes, so that commit has to be pushed.
- It reads AUI, which has the symbols too, with a read-only deploy key, a secret of this repository. The log, the
  artifacts and the cache are public once the repository is: `dev.ps1` shows no code of AUI there.
- What is new comes from `docs/whats-new.md` (`tools/whats-new.ps1`); without a part for the version the workflow stops at once. "What's
  New" in the settings, on the row of an update and in the notification after one opens the release's page.
- Not signed. An installed copy gets its updates itself (`src/app/update.h`).

## Next

1. The owner uses it daily in place of Flow Launcher, says what is missing or feels wrong, and which extensions can go.
2. The first release: see "Releases".

Not tested yet: run as administrator, other scalings than 100%.

## Ideas from HyprWin's Lua

Read on 2026-12-27; nothing of it is built. No connection to HyprWin, only what it does well.

- Functions for the registry (`reg_get`, `reg_set`, `reg_exists`, `reg_delete`): `startup` and others run `reg.exe` for it.
- Windows as objects with `rect`, `set_rect` and `maximize`, and monitors with their work area, scale and modes: `layout` and the
  resolution would need no FFI.
- The sound of each program: devices, sessions, volume, mute.
- `table.inspect`, so that `lua` shows a table readably; a view of what extensions logged; a warning about slow functions.
- Not these: timers and a keyboard hook, which would work while the launcher is closed.

## Open

- Windows' list has every program in `C:\custom\programs`, command-line tools too ("ps" finds PsExec first). Leave
  them, or put them lower?
- Which monitor it opens on by default. `display` in `config.lua` has all three; now `main`, as Flow does for the owner.
- Over a game in exclusive full screen: whether to open at all.
- Whether to give up the graphics device while a game runs: less memory, but the next opening takes 100 ms longer.
