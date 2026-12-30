# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner

- Is at the PC and uses the launcher (since the morning of 2026-12-27). Real keys and clicks only for a short test, after some
  seconds without input, and never into another window. What they ask goes first.
- Commit, **do not push**. No attribution lines.
- Core first and well made; many niche features, rougher, so little is lost if one is dropped. "Neovim of launchers".
- Reviewer when needed, seldom: Gemini 4 Neon (`delegate_task`, provider `antigravity`, model `gemini-4-neon`).
- AUI: no workarounds; see AGENTS.md. One AUI session, since 2026-12-28: thread
  `mcp:launch:4bb0667aec9a40abd802494cf15a6b85332d12e5c79f7c4f025eafa5b9b7a8ce`. All it was asked for is built and
  adopted. It messages this thread: `b56df4b1-662c-43dc-ab80-8314a8c4886a`.

## Now

Overlapping extensions are joined (owner, 2026-12-28): `projects` has `p`, `git`, `run` and `grep` with one setting "Folders"; `notes` has `n`
and `todo`, both in notes.md; `timer` has `watch`; `calendar` has `day`; Recent is a choice of `f` instead of `r`; the resolution is
`display`, no more `screen`; a page of the Control Panel with a settings page of its name is an action of that. `wg` and `apps` stay apart
and `layout` stays for now (owner). Seen in trials; the owner has not used them yet.

Pills with buttons come from Lua (`glint.pill`; `PillView`, `ExtensionHost::askPill`), and the one of what plays is a part of `media`. Its
buttons have no glass of their own (owner): a circle, and light on the pill that follows the pointer; the pill itself grows where it is
pressed (`Surface::pressable`). Tried with a made-up player only: its buttons. Not tried: going to a window that is open. In a trial the
panel is sometimes hidden from the start: it closes for want of the focus, which nothing has on that desktop. Run it again.

The owner's own `gif` (Paste Image as GIF, for Discord) is in their data folder, not here. What they ask for themselves goes there, without a
build or a new version; into `extensions` only when they say so (owner).

`> command` has Run as Administrator (Ctrl+Shift+Enter; owner): what it writes comes through a pipe into a pill and a notification, because
the panel closes when Windows asks. Tried without the elevation only: the real question of Windows was not tried. The page Log in the settings
is new (owner), made after keetv2's. Its menu "Log File" and Copy Problems were seen but not pressed.

A friend of the owner: T3 Code opened through Glint 0.3.0 shows no providers, also after a restart; from the Start menu it does (to be confirmed).
Cause not proven. Found and fixed in 0.3.1: after Restart Glint, and after a change of variables, some kept `%name%` in their values
(`expandVariables`), which Explorer fills in. If it still happens, `tools/compare-environment.ps1` on their PC shows what T3 was given.
Glint started from a session of an agent hands that session's variables to all it opens (`docs/plan.md`, Environment, keeps them on purpose):
start it through Explorer. The owner has been asked whether it should drop them.

The emoji picker (`e`) is taken out (owner, 2026-12-28): Windows' own (Win+.) opens at the caret and inserts without taking the focus,
which Glint is not allowed to do. `sym` stays. The setting `emojiFont` is gone too (owner, 2026-12-29). The picker's list is in git
(`6d8a6fa:extensions/emoji/emoji.txt`), for a picker in keetv2. Not built, on our advice, which the owner did not object to: reading the selection by UI
Automation, typing text with `KEYEVENTF_UNICODE`, and a TSF client for AUI's text field.

In terminals `glint.selectedText` and `selectedFiles` press Ctrl+Insert, since Ctrl+C with nothing selected ends the program there
(`isTerminal` in `windows_desktop.cpp`). Not tried with real keys. A terminal inside an editor or another program still gets Ctrl+C.
Ctrl+G with nothing typed or selected just closes, and the row "Search Google" shows the key as the owner has it.

Still to adopt from AUI's `docs/aui-changes.md`: `71133fcb` (graphics memory freed when the last window hides; it is in the build). Check
with `shots` that graphics memory falls when the panel closes, ideally on the laptop's Iris Xe, then take our name out there.

The command line for other programs is built: `--query`, `--toggle`, `--run` and `--pick` (`docs/command-line.md`). The owner has not used
`--toggle`, `--run` and `--pick` yet. `./dev.ps1 test` has it in the parts `start`, `handover` and `pick`; `{run ...}` of the trial starts a list there.

Built and seen in trials: settings of extensions (`glint.option`), other keywords, Modify and Revert to Original, pills, Lua with
colors, labels on tiles (`accessory`), `shots` with month folders, pointing that does not scroll,
the Extensions page going to the copy after Modify (with `editor = "where.exe"` in the trial's `config.lua` no editor opens).

Glint is installed on the owner's laptop too, the same version as here. How to work there:
- `ssh -o BatchMode=yes laptop "..."` and `scp`, through beam, which has to run there; the shell is cmd. It is also linked in T3 as
  "book2pro".
- What SSH starts has no screen. Anything with a window goes through `schtasks /create /it` and `/run`, then `/delete`. To update:
  `./dev.ps1 package`, copy `build/dist/Glint-*-Setup.exe` to its `%TEMP%`, run it so with `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART`.
- `bash tools/laptop/run.sh` measures frame rates there; results are in `docs/measurements.md`. Not measured: on battery.
- The owner may be using it: say so before windows open there, and leave nothing open. Flow Launcher is installed there too and
  also wants Alt+Space.

The owner has tried what changes the PC, and all of it works: wallpaper, resolution, dark mode, services, uninstalling, run as
administrator.
`apps` leaves out Windows components that cannot be opened (codecs, context menus).
Not tried: Modify with the owner's real editor, and global shortcuts of extensions, which were tested without pressing them.

- `play` reads which games are owned from Steam's own files (`extensions/games/licenses.lua`); a new form of them gives no "Owned".
- `beam` is not among the actions of files unless its setting says so (owner: too much). In `shots` Enter copies the picture;
  a click with Ctrl does what Ctrl+Enter does, in every list. That click was not tried.
- `beam` sends and makes links in pills, with `beam --json` (0.1.4, its `docs/json.md`); an older beam opens its window. Tried with two
  copies of beam on this PC (`--home`), not with the laptop, nor somebody downloading from a link.
- Files are found with `f` only (owner). The setting "Files in the normal search" of `files` (`below`, off) brings them back there.
- Memory: `docs/measurements.md`. A friend saw 490 MB, 327 MB in Task Manager, with an old version. Icons of files were kept without end
  and names of files took twice as much; both are fixed. Which of the two it was there is not known: ask what a new version takes.
- `kill` has one row for all processes of a program (name and path) with their sums; Enter ends them all, Ctrl+Enter shows each. Memory
  is the private working set, as in Task Manager. Processor and graphics card are measured for half a second (`glint.processUse`), again
  after 10 s at the earliest, and only while `kill` is open.
- `choices` of a list are a control beside the field, AUI's `Picker` with `PickerStyle::Tabs`. Its labels are in the
  system's font, not the owner's. Tab and Shift+Tab, or a click. `kill`, `wg`, `c`, `f` and `apps` (Recent and Size only, owner) have it.
- Shift+Enter pastes and stays open (`again` in an action; owner): `sym`, `c` and snippets. Shift may stay held for the next one:
  the paste no longer waits for it to be let go, and the held Shift is lifted and pressed again around the Ctrl+key within one `SendInput`
  so no real key comes between; a held Enter does it once per press, not once per repeat (`doesAgain`). The grid arrows move the selection
  while Shift is held too: `Panel::key` strips a `shift+` prefix before the tiles' left/right, so Shift+Left/Right no longer fall through to
  the field and select its text (owner). Tried with real keys (single taps) on a text field in round 3, and Shift+Right in an offscreen
  trial; not tried with Shift truly held down.
- A pasted `sym` or snippet (`glint.paste(text)`) and `glint.selectedText`/`selectedFiles` only borrow the clipboard (`ClipboardLoan`,
  `windows_clipboard.h`, which says what cannot be kept): it is taken just before the keys are pressed, and all that was there, pictures and
  formatting too, comes back however it ends, unless somebody copied something newer. The pasted text and what comes back are marked, so
  neither Win+V nor `c` records them again. Above 256 MB or a second nothing is pasted, instead of losing what was copied; the log says so.
  Tested on a clipboard of its own (part `loan`), never with real keys: the owner should copy a picture, formatted text from Word and cells from Excel, paste
  a `sym` each time, and see that the clipboard is as before and Win+V has nothing new. The `c`-history paste (`glint.paste()` with no
  text) still just presses Ctrl+V. The 90 ms for the other program to read are a guess: a slow one could paste the old text.
- Enter hides the panel before the program is opened: with one that took Windows 80 ms, it was gone after 15 ms in a trial instead of 107.
  Not tried with the owner's programs: whether each still comes to the front, above all one that starts slowly, as the panel is no longer in
  front by then. The Glint in use here is 1.1.0, with AUI 8c08225; 1.0.0 is the release.
- Some icons of files stay away until the panel closes when Windows does not hand them out the first time (5 of 43 in one trial with a
  cold start). It was so before too: `Pictures` does not ask again. Not fixed; the owner has not named it.
- The official emoji picker's no-focus text insertion (`TextInputHost.exe`, TSF4) is not usable by Glint: it is the
  `Windows.UI.Input.Preview.Text` / internal `Windows.Internal.UI.Input.Text` API, gated behind the `foregroundTextAccess` capability
  and a Store-issued Limited Access token. A test build created the objects but the input service kept access at "none" and inserted no
  text (confirmed on the laptop, 2026-12-28). So our hold-the-panel-and-paste way stays. No code or notes left behind from the check.
- `git`: Enter opens the commits on the website (owner: lists of commits here were useless).
- The symbol of "Commits" flickered for the owner when its actions were opened: for a moment only one of its three lines was there. Not
  seen in about 40 pictures of that slide in trials, so the cause is not known. Ask whether other symbols do it too.
- `large` and `apps` count folders themselves (`glint.folderSizes`), without PowerShell. A program's size is without those that
  lie in its folder, such as the games in Steam's.
- `mixer` (`vol spotify 40`) changes the volume per program (owner; HyprWin has only the PC's own). The owner uses it.
- `wg` has Search, Updates and Installed; `wgu` begins with the updates. It works for the owner. winget does not update a program
  whose installer has changed (LLVM, code 0x8A15008E); after that has failed its row offers Reinstall. Tried with a made-up winget only. It runs in a terminal that nobody
  sees (`terminal` of `glint.execute`), because winget tells the progress of a download only there. Tried with real downloads.
- LLVM is 23.1.7 since 2026-12-28. After such a change `cpuid.h` is not found until `cmake --preset release --fresh`, then all is built again.
- The settings window, when led to an extension, shows its name in blue until something else is clicked (owner).
- Extensions that need a program offer to install it with winget (`glint.missing`; owner): zoxide, yt-dlp, gh, FFmpeg and git. gh that is not signed in offers that. The row was seen in a trial; a real installation and the sign-in were not tried.
- "Extension Settings" is among the actions of every command and item (owner), and opens the settings window at that extension.
- `c` is Glint's own clipboard history; recording and opening it with Super+V through HyprWin work for the owner. Its rows show the text,
  picture or files themselves (`content`). Not tried: pasting copied files into
  Explorer, and pointing and clicking in rows of different heights with the real mouse.
- `define` is a search of words, wished by a friend of the owner. Its preview opens by itself (owner). Seen in trials only; neither has used it yet.
- The owner deletes `C:\custom\code\launcher` and the T3 project "launcher" after the next restart.

Seen while filming: as the panel grows or shrinks, the list sticks out a few points at the round lower corners, because it is cut to a
rectangle (`.clipped()` in `src/app/panel.cpp`), not to the shape of the glass. Not fixed.

When the owner says not to stop, go on with the queue without a closing report.

Typing goes to the panel whenever it is asked for (`docs/plan.md`, Rows and actions). Proven cause: a click beside the field. The owner's
own case, another window taking the focus without such a click, was never reproduced, so ask whether it still happens. Not tried: the
real keys of the shortcut, `--pick`, the tray, the settings window beside it, dialogs, an elevated or full-screen window in front.

Look with `tools/trial-panel.ps1`: a trial copy on a hidden desktop, its data apart, no real keys. A copy with `GLINT_DATA` set
runs beside the one in use. It opens nothing, only writes `opened.txt` in its data: a browser once
started on that desktop took all addresses of the PC unseen. Notifications of a trial are real ones and show on the owner's screen.

**Real keys only while a window of ours is in front** (one Escape too many went to the owner's Paint), and not while the owner
works. **At the end Glint runs again without `GLINT_DATA`.**

- `startup` reads all places itself (`glint.startupEntries`, `windows_autostart.cpp`): registry, startup folders, tasks except Windows'
  own, Windows apps, and whether Task Manager has them off. Its preview opens with F1 only and shows `facts` (owner). Switching an entry of the
  user was tried with a made-up one; not tried: what asks for an administrator (all users, tasks), switching a Windows app, and Show in
  Registry Editor.
- The version is told with the commits of Glint and AUI (owner): Settings > General > About, the log, Copy Problems, the file's properties
  (`cmake/BuildInfo.cmake`). A release has `glint.pdb` beside the installer (owner). That part of the workflow has not run yet. The PDB
  names functions and files of AUI, but has none of its source; the owner agrees.
- Glint updates itself (owner; `src/app/update.h`), after keetv2's way: an installed copy asks GitHub once a day at most, after the panel's
  first picture, downloads the installer into `%LOCALAPPDATA%\glint\update` and checks its SHA-256. "Restart to Update" is then the last row of its own on
  the empty panel and in Settings > General > About. The setting is `updates`. A build is not installed, so the owner's own copy here never
  updates. The installer moves the old one aside whole (`Glint.previous`) and puts it back when it fails.
  Tried for real: 0.9.0 got 1.0.0 from GitHub; a file in use; a setup that had died half way. Not tried: a failure while files are copied, and
  the notification "Glint was updated". 1.0.0 and older cannot do it: 1.1.0 has to be installed by hand once. There is no signature: who can change a release on
  GitHub reaches every copy, as with keetv2.

## Decided by the owner

- All extensions are on in a new installation. Taken out: `ask` and the part of `selection` that used Claude (its answers had no place to
  be read; perhaps later again, with Codex too), `news`, `random`, `record`; `coin` is part of `currency` (`cc`), `tube` of `youtube`.
- The licence is PolyForm Noncommercial with use at work allowed, selling not, and any licence for extensions (`LICENSE.md`). So it is
  "source available", not "open source".
- The name is Glint; the icon is design 6, "Pane" ("for now"), drawn by `python make.py` in `C:\custom\code\cpp\glint-icon`, which
  writes `glint.ico` and `icon.png` for `src/app` and `docs/pictures`.
- No volume or brightness of the PC: HyprWin does both (extension `volume` and `bright` taken out). The volume per program is ours (`mixer`).

## Waiting for the owner

- The repository is public since 2026-12-30 and 1.0.0 is the first release (owner); AUI stays private. The next one: raise the version,
  push both with the owner's leave, AUI at least up to `aui.rev`, then `gh workflow run release.yml`. The secret `INPUTS_DEPLOY_KEY` is
  no longer used and can be deleted.
- The README stays as it is for now (owner). Its pictures are from the first film (`C:\custom\media\editing\projects\glint-release`). New
  films, loops and a mosaic of features: `C:\custom\media\editing\projects\glint-showcase` (its README; the owner has to choose, and says
  whether the covers of games may be public). None of them is in the README yet.

## Queue

2. What the owner finds while using it: this goes first.
3. More ideas of its own.
4. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- The tray icon is a magnifying glass: AUI takes only symbols there. Our own picture would be a request.
- Whether HyprWin covers window halves; then the extension `layout` can go.
- Links in descriptions (AUI's `markdownLinks`) open `https` only: a click on a `file` link does nothing (tried). One on a real web link was
  not tried.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` has not been run for real here: Glint in daily use is still the one in `build/release`. The installer was
  tried in a folder of its own: first install, update, uninstall.

## Waiting for AUI

- Nothing. AUI's expanding `Section` is not used: it would make each of the 70 extensions a section of its own instead of a row in one list.
