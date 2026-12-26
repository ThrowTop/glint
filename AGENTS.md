# launcher

The owner's own app launcher for Windows, in place of Flow Launcher. "launcher" is a working name. It stays running,
opens on a shortcut, and is drawn with AppleUIKit (AUI).

Build with `./dev.ps1`, test with `./dev.ps1 test`, start with `./dev.ps1 launch`. `tools/test-panel.ps1` pictures and times
the panel. There is no command-line version (owner).

Read `docs/plan.md` when a session starts, and keep it current: what is decided, open and next, no history.

## Rules (owner)

- Opening is instant. This matters most: no feature, animation or extension may delay the first picture or typing.
- It costs nothing while it is closed: no timers, polling, file watchers, keyboard hooks or drawing. Accepted: the memory
  of a ready AUI window, and the graphics driver's own thread (`docs/measurements.md`).
- It looks and moves like macOS, with AUI's Liquid Glass and animations.
- The glass behind the panel is a setting: static, live or none. Static comes first. Live is about 60 pictures a second,
  never more, and is not built while it would hide the launcher from OBS and screenshots.
- Extensions are written in LuaJIT (`docs/extensions.md`).
- No connection to HyprWin: no shared code, calls or helper file. Its LuaJIT code is worth learning from
  (`C:\custom\code\hw\hyprwin\src\lua`).
- It registers its own shortcut with Windows (`RegisterHotKey`).

## Working with AUI

AUI is a separate repository with its own rules: `C:\custom\code\AppleUIKit`. What it lacks gets a row under `launcher` in
its `docs/aui-notes.md`; no workaround here. What it has built for us is in its `docs/aui-changes.md`. An app's session
changes and commits only those two files there.
