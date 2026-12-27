# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner's orders (night of 2026-12-27, then away; they look in the morning)

- **Never end a turn with a report while they are away.** After a compaction read this file and go on with the queue. An
  empty queue is filled with new ideas; "nothing half done" is no reason to stop.
- Work on your own and do not stop. Do not wait for answers. Commit, **do not push**. No attribution lines.
- Core features first and well made. Then many niche features, rougher, so little is lost if the owner drops one: build
  more different things instead of polishing. "Neovim of launchers", with the core first. Named: the right arrow
  animating smoothly, yt-dlp as in Filey, more for Lua, file and image preview, a choice of font.
- Real mouse and keyboard input is allowed for tests this night.
- Reviewer when needed, probably seldom: Gemini 4 Neon (`delegate_task`, provider `antigravity`, model `gemini-4-neon`).
- AUI: no workarounds; see AGENTS.md. One AUI session, started for this:
  thread `mcp:launch:9ff88e90ce61035979bc5c93dd7bef51e5d95be5f0d7a439d03013fa2f4a2b2b`. This session is thread `a9b761cb-ca18-4a2d-b2ab-b70d984da917`. If this project is truly
  finished, tell the AUI session to go on with the other rows of `aui-notes.md`.

## Now

The queue, from the top. Everything up to the core customization (sizes, hotkeys that run, recall, `?`) is built.

Trying things out: start with `LAUNCHER_DATA` set to a folder in the scratchpad, so the owner's history stays clean. **At the
end start it again without the variable.**

## Queue

1. Marking several files (a key), and actions for all of them.
2. More extensions: regular expressions, documentation search (cppreference, MDN), GIFs, window layouts, bulk rename.
3. Try what was built but never tried: next/previous/seek in `media`, unpack and hash, Open With, setting a wallpaper, resolution, dark
   mode, services, removing a startup program, git pull/push/commits, `json`, `crate`, `pip`, installing and updating an
   extension, saving a to do, `shots`, Capture Part of Screen, Search Selected Text, winget install, run as administrator.
4. One review by Gemini of the C++ made this night.
5. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\launcher` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- Emoji have one color, and newer ones are wrong, in every AUI app: this Windows lacks the value `Segoe UI Emoji (TrueType)` in
  its font registry. The command that puts it back is in AUI's `docs/status/handoff.md`, "Known failures". Nobody has run it.

## Waiting for AUI

A TextField beside a Text does not fill the width (row in its `aui-notes.md`): the field is narrower beside a tile's name.
