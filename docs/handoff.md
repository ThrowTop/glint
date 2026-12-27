# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner

- Is at the PC and uses the launcher (since the morning of 2026-12-27). Real keys and clicks only for a short test, after some
  seconds without input, and never into another window. What they ask goes first.
- Commit, **do not push**. No attribution lines.
- Core first and well made; many niche features, rougher, so little is lost if one is dropped. "Neovim of launchers".
- Reviewer when needed, seldom: Gemini 4 Neon (`delegate_task`, provider `antigravity`, model `gemini-4-neon`).
- AUI: no workarounds; see AGENTS.md. One AUI session: thread
  `mcp:launch:63d92715f13bab4f50f66097faa0875e714fad3df1283a0b1b89644c316970e9`.

## Now

Built and seen in trials: settings of extensions (`glint.option`), other keywords, Modify and Revert to Original, pills for what is
going on, Lua with colors. Global shortcuts of extensions were tested without pressing them.

A pill for `beam`: `beam send` prints its progress only to a terminal (`src/main.cpp` in `C:\custom\code\beam`), so it needs a
change there first, and the extension then reads the lines. Not decided by the owner yet.

The queue, from the top. Everything up to the core customization (sizes, hotkeys that run, recall, `?`) is built.

Look with `tools/trial-panel.ps1`: a trial copy on a hidden desktop, its data apart, no real keys. A copy with `GLINT_DATA` set
runs beside the one in use. Notifications of a trial are real ones and show on the owner's screen.

No file was sent with `beam` yet; its list is right.

**Real keys only while a window of ours is in front** (one Escape too many went to the owner's Paint), and not while the owner
works. **At the end Glint runs again without `GLINT_DATA`.**

## Decided by the owner

- The name is Glint; the icon is design 6, "Pane" ("for now"), drawn by `python make.py` in `C:\custom\code\cpp\glint-icon`, which
  writes `glint.ico` and `icon.png` for `src/app` and `docs/pictures`.
- No volume or brightness: HyprWin does both (extension `volume` and `bright` taken out).

## Queue

1. Try what was built but never tried: setting a wallpaper, resolution, dark mode, services, removing a startup program (all of them
   change the owner's PC, so rather with them), Search Selected Text, winget install, run as administrator.
2. What the owner finds while using it: this goes first.
3. More ideas of its own.
4. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- The data folder `C:\custom\config\launcher` could be called `glint` too.
- Its `extensions` folder has copies of `beam` and `extensions` that take the place of those that come with Glint. The one of
  `extensions` is an older version, so its fixes do not arrive. Revert to Original in the settings does it, if they are not there
  on purpose.
- The tray icon is a magnifying glass: AUI takes only symbols there. Our own picture would be a request.
- `./dev.ps1 install` puts Glint in its own place, so that a build does not close the one in use.
- Whether HyprWin covers window halves; then the extension `layout` can go.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\glint` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- The emoji font is Windows' own again; seen after they have signed in again.

## Waiting for AUI

- A window that shows without taking the focus, for the pills while the panel is closed (`docs/aui-notes.md`, 2026-12-27).
- `DisclosureGroup` and a Lua grammar; not blocking. Ours: `src/app/settings_window.cpp`, `src/app/lua_syntax.cpp`.
