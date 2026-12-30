# Glint

The owner's own app launcher for Windows, in place of Flow Launcher. The code's namespace is still called
`launcher`; the Lua table is `glint` (`launcher` is the same one, for older files). It stays running, opens on a shortcut, and is drawn with AppleUIKit (AUI).

Build with `./dev.ps1`, test with `./dev.ps1 test`, start with `./dev.ps1 launch`, make the installer and run it with
`./dev.ps1 install`. `tools/trial-panel.ps1` pictures the
panel and the settings on a desktop that is never shown, without disturbing the owner: use it first. `tools/test-panel.ps1`
does it on the screen with real keys, and times the opening. There is no command-line version (owner).

Read `docs/handoff.md` (what is being worked on) and `docs/plan.md` (what is decided and open) when a session starts or was
compacted, and keep them current, without history.

## Rules (owner)

- Opening is instant. This matters most: no feature, animation or extension may delay the first picture or typing.
- It costs nothing while it is closed: no timers, polling, file watchers, keyboard hooks or drawing. Accepted: the memory
  of a ready AUI window, and the graphics driver's own thread (`docs/measurements.md`). One exception: the clipboard history
  records each copy when Windows tells of it (`AddClipboardFormatListener`), on a thread of its own, and not at all when it is off.
- It looks and moves like macOS, with AUI's Liquid Glass and animations.
- The glass behind the panel is a setting: static, live or none. Static comes first. Live is about 60 pictures a second,
  never more, and is not built while it would hide the launcher from OBS and screenshots.
- Extensions are written in LuaJIT (`docs/extensions.md`).
- No connection to HyprWin: no shared code, calls or helper file. Its LuaJIT code is worth learning from
  (`C:\custom\code\hw\hyprwin\src\lua`).
- It registers its own shortcut with Windows (`RegisterHotKey`).

## Releases

- What is new is written by hand in `docs/whats-new.md`, under the version's number, for the people who use Glint (owner): new
  features and fixes that they notice, a line or two each, in plain words. Never a list of commits, nor one made from them, and
  nothing about code, builds or tests.
- It is written with the change itself, not only before a release. The release workflow stops when the version has none.
- The first look after an update is that page, so it says also what somebody has to do by hand.
- Push and release only when the owner says so. `docs/plan.md`, "Releases", has how it works.

## Working with AUI

AUI is a separate repository with its own rules: `C:\custom\code\AppleUIKit`. As in keetv2 (owner):

- Use its public API (`src/aui.h`) only. Reading all of it is allowed; changing its code from here is not.
- What it lacks or gets wrong gets a row under `glint` in its `docs/aui-notes.md`, blocking or not. No workaround: leave
  that part out or plain until AUI has it.
- What it has built for us is in its `docs/aui-changes.md`: adopt the oldest first, check it, take our name out; the last
  name deletes the entry. No message only to confirm.
- A session here changes and commits only those two files there, at once, with explicit paths.
- `dev.ps1` builds AUI's last commit (`build/aui-head`), never its working tree, which its sessions edit.
- What the other side needs is in those files and in commits, never only in a message. The AUI session to talk to is in
  `docs/handoff.md`; ask it in every message to message back when it is done (owner).
