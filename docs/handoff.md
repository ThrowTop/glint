# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner

- Is at the PC and uses the launcher (since the morning of 2026-12-27). Real keys and clicks only for a short test, after some
  seconds without input, and never into another window. What they ask goes first.
- Commit, **do not push**. No attribution lines.
- Core first and well made; many niche features, rougher, so little is lost if one is dropped. "Neovim of launchers".
- Reviewer when needed, seldom: Gemini 4 Neon (`delegate_task`, provider `antigravity`, model `gemini-4-neon`).
- AUI: no workarounds; see AGENTS.md. One AUI session: thread
  `mcp:launch:9ff88e90ce61035979bc5c93dd7bef51e5d95be5f0d7a439d03013fa2f4a2b2b`. This session is thread `a9b761cb-ca18-4a2d-b2ab-b70d984da917`.

## Now

The queue, from the top. Everything up to the core customization (sizes, hotkeys that run, recall, `?`) is built.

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

- The folder `C:\custom\code\launcher` could be called `glint` too; it needs this session and AUI's documents to follow.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\glint` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- The emoji font is Windows' own again; seen after they have signed in again.

## Waiting for AUI

Nothing.
