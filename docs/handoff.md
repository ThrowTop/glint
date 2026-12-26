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

Core: animations (list, actions), going to a running program, look (font, size, appearance), settings window.

## Queue

1. Core: the above, then file search and a preview of files and images.
2. What the owner used in Flow: colors, currency, environment variables, YouTube downloads (yt-dlp and ffmpeg are installed).
3. Lua: web requests, programs with output, JSON, storage, clipboard, previews, lists within lists, keys, themes.
4. Niche: open windows, system commands, clipboard history (Windows keeps one, so nothing of ours runs while closed; it is
   on for the owner), units, emoji, web searches, snippets, folders by path, a command line, timers, notes.

## Waiting for AUI

See `launcher` in AUI's `docs/aui-notes.md`.

## Known

- `tools/test-panel.ps1` leaves the launcher restarted, because of the row about pictured windows.
