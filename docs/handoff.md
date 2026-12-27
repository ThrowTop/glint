# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner

- Is at the PC and uses the launcher (since the morning of 2026-12-27). Real keys and clicks only for a short test, after some
  seconds without input, and never into another window. What they ask goes first.
- Commit, **do not push**. No attribution lines.
- Core first and well made; many niche features, rougher, so little is lost if one is dropped. "Neovim of launchers".
- Reviewer when needed, seldom: Gemini 4 Neon (`delegate_task`, provider `antigravity`, model `gemini-4-neon`).
- AUI: no workarounds; see AGENTS.md. One AUI session: thread
  `mcp:launch:9ff88e90ce61035979bc5c93dd7bef51e5d95be5f0d7a439d03013fa2f4a2b2b`.

## Now

The repository was moved here by a copy of `C:\custom\code\launcher` (all but `build`). First: look
that its last commit (`e2e22ab`) is in the history here and nothing there is uncommitted, then delete that folder and its T3
project "launcher" (the owner asked for it), and take this paragraph out.

The queue, from the top. Everything up to the core customization (sizes, hotkeys that run, recall, `?`) is built.

Asked of AUI, first: rows lose their left edge while the panel gets narrower (row "Animated geometry" in its `aui-notes.md`).
Adopt the fix when `aui-changes.md` names glint, and look at `gl` typed after a list with a preview.

Not seen in the real window yet: the settings' Extensions page (search in the toolbar, names as "files (f)"), its smallest
size, and the list of `beam`; no file was sent with `beam`.

**Send keys only while a window of ours is in front** (one Escape too many went to the owner's Paint). Trying things out: start with `GLINT_DATA` set to a folder in the scratchpad, so the owner's history stays clean. **At the
end start it again without the variable.**

## Decided by the owner

- The name is Glint; the icon is design 6, "Pane" ("for now"), drawn by `python make.py` in `C:\custom\code\cpp\glint-icon`, which
  writes `glint.ico` and `icon.png` for `src/app` and `docs/pictures`.
- No volume or brightness: HyprWin does both (extension `volume` and `bright` taken out).

## Queue

1. Try what was built but never tried: setting a wallpaper, resolution, dark mode, services, removing a startup program (all of them
   change the owner's PC, so rather with them), installing and updating an extension from GitHub, Search Selected Text, winget
   install, run as administrator.
2. What the owner finds while using it: this goes first.
3. More ideas of its own.
4. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- The data folder `C:\custom\config\launcher` could be called `glint` too.
- The tray icon is a magnifying glass: AUI takes only symbols there. Our own picture would be a request.
- `./dev.ps1 install` puts Glint in its own place, so that a build does not close the one in use.
- Whether HyprWin covers window halves; then the extension `layout` can go.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\glint` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- The emoji font is Windows' own again; seen after they have signed in again.

## Waiting for AUI

Nothing.
