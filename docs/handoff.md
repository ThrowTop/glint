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

Batch 1 of the queue. The API in C++ first, then the extensions that use it.

Trying things out: start with `LAUNCHER_DATA` set to a folder in the scratchpad, so the owner's history stays clean. **At the
end start it again without the variable.**

## Queue

1. Lua: `launcher.fileActions` (extensions add actions to every row that is a file), playing media, the text in a picture,
   a color or a region from the screen, the text selected in the window before, files onto the clipboard.
   Extensions for them: `media`, `screen`, `convert` (ffmpeg), `selection` (Claude, translate), file actions (zip, hash,
   rename, recycle).
2. As a Neovim: an extension manager (new from a template, install from git, update, remove), a Lua prompt, commands
   and items in `config.lua`.
3. Rows as tiles (emoji, pictures, wallpapers), if AUI has what it takes.
4. More: text in files, git state of all projects, Steam, translate, time zones, services and startup programs, dark mode,
   screen recording, large files, packages (npm, crates), regular expressions, JSON, calendar, documentation search.
5. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\launcher` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- Emoji have one color, and newer ones are wrong, in every AUI app: this Windows lacks the value `Segoe UI Emoji (TrueType)` in
  its font registry. The command that puts it back is in AUI's `docs/status/handoff.md`, "Known failures". Nobody has run it.

## Waiting for AUI

Nothing.
