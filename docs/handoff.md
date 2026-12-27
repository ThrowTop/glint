# Handoff

What is being worked on, so a new or compacted session can go on. Rewrite it with every commit that changes it; no history.

## The owner's orders (night of 2026-12-27, then away; they look in the morning)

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

Nothing half done. The review by Gemini Neon of commit 69520bb is worked in.

Trying things out: start with `LAUNCHER_DATA` set to a folder in the scratchpad, so the owner's history stays clean. **At the
end start it again without the variable.**

## Queue

1. More rough extensions. The owner has not seen any but `kill`; the newest are `history` (`h`), `qr`, `cheat` and the new
   `vol` with the devices.
2. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\launcher` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.
- Emoji have one color, and newer ones are wrong, in every AUI app: this Windows lacks the value `Segoe UI Emoji (TrueType)` in
  its font registry. The command that puts it back is in AUI's `docs/status/handoff.md`, "Known failures". Nobody has run it.

## Waiting for AUI

Rows of `launcher` in AUI's `docs/aui-notes.md`: the height of a Toggle's row (long descriptions of extensions overlap), and
resizing a window (a new number of rows counts from the next start).
