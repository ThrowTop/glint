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

Nothing is half done; all is committed. **First: adopt what AUI has built for us** (`docs/aui-changes.md` there, name glint):

1. `scrollTo` for rows of a `Form` (`4e160b11`): after Modify the Extensions page scrolls up to the copy, which is at the top then.
   In `src/app/settings_window.cpp`: a `ScrollViewReader` around the `Form` in `body`, and a counter that the Modify button raises,
   with `onChange` and `scrollTo(name of the extension, UnitPoint::Center)` in `withAnimation`. The rows of both sections have the
   same id now; if it finds the old one, give those in "Your own" another. Seen working when a trial does: `{wheel -5}`, expand
   a row, click Modify, with `editor = "where.exe"` in the trial's `config.lua` so that no editor opens.
2. `DisclosureGroup` (`87c709de`) in place of our chevron rows there, if the box and the switch still fit in its label.
3. `SyntaxGrammar::lua()` in place of `src/app/lua_syntax.cpp`.
4. `orderFrontRegardless` is not needed: pills show only while the panel is open, the owner wants it so.

Built and seen in trials: settings of extensions (`glint.option`), other keywords, Modify and Revert to Original, pills, Lua with
colors, labels on tiles (`accessory`), `shots` with month folders, pointing that does not scroll. Not tried: Modify with the owner's
real editor, and global shortcuts of extensions, which were tested without pressing them.

- `play` reads which games are owned from Steam's own files (`extensions/games/licenses.lua`); a new form of them gives no "Owned".
- A pill for `beam` comes when the owner has changed beam: `beam send` prints its progress only to a terminal (`src/main.cpp` in
  `C:\custom\code\beam`). No file was sent with `beam` yet; its list is right.
- Emoji are dots in trials. Windows' own font was put back on 2026-12-27, after the owner's last sign-in, so a restart probably
  mends it. Look again after it.
- The owner deletes `C:\custom\code\launcher` and the T3 project "launcher" after the next restart.

When the owner says not to stop, go on with the queue without a closing report.

Look with `tools/trial-panel.ps1`: a trial copy on a hidden desktop, its data apart, no real keys. A copy with `GLINT_DATA` set
runs beside the one in use. Notifications of a trial are real ones and show on the owner's screen.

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
- The tray icon is a magnifying glass: AUI takes only symbols there. Our own picture would be a request.
- Whether HyprWin covers window halves; then the extension `layout` can go.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` copies the launcher to `%LOCALAPPDATA%\Programs\glint` and starts it there, so building does not stop
  the one in daily use. It works in a trial folder; it has not been run for real. Open at Login has to be switched on again there.

## Waiting for AUI

Nothing; see "Now".
