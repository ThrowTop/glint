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

Nothing is half done; all is committed, and all that AUI has built for us is adopted. Go on with the queue.

Built and seen in trials: settings of extensions (`glint.option`), other keywords, Modify and Revert to Original, pills, Lua with
colors, labels on tiles (`accessory`), `shots` with month folders, pointing that does not scroll,
the Extensions page going to the copy after Modify (with `editor = "where.exe"` in the trial's `config.lua` no editor opens).
Glint is installed on the owner's laptop too (SSH host `laptop`, through beam), from `dev.ps1 package`; its frame rates are in
`docs/measurements.md`. On battery they were not measured.
Uninstalling was tried with an entry made for it, not with a real program; removing a Windows app (`Remove-AppxPackage`) only with
one that does not exist.
Not tried: Modify with the owner's real editor, and global shortcuts of extensions, which were tested without pressing them.

- `play` reads which games are owned from Steam's own files (`extensions/games/licenses.lua`); a new form of them gives no "Owned".
- `beam` is not among the actions of files unless its setting says so (owner: too much). In `shots` Enter copies the picture;
  a click with Ctrl does what Ctrl+Enter does, in every list. That click was not tried.
- `beam` sends and makes links in pills, with `beam --json` (0.1.4, its `docs/json.md`); an older beam opens its window. Tried with two
  copies of beam on this PC (`--home`), not with the laptop, nor somebody downloading from a link.
- Emoji are drawn in color again. The extension leaves out those that Windows' font does not have yet (`inFont` in its `init.lua`).
- The owner deletes `C:\custom\code\launcher` and the T3 project "launcher" after the next restart.

When the owner says not to stop, go on with the queue without a closing report.

Look with `tools/trial-panel.ps1`: a trial copy on a hidden desktop, its data apart, no real keys. A copy with `GLINT_DATA` set
runs beside the one in use. Notifications of a trial are real ones and show on the owner's screen.

**Real keys only while a window of ours is in front** (one Escape too many went to the owner's Paint), and not while the owner
works. **At the end Glint runs again without `GLINT_DATA`.**

## Decided by the owner

- The licence is PolyForm Noncommercial with use at work allowed, selling not, and any licence for extensions (`LICENSE.md`). So it is
  "source available", not "open source".
- The name is Glint; the icon is design 6, "Pane" ("for now"), drawn by `python make.py` in `C:\custom\code\cpp\glint-icon`, which
  writes `glint.ico` and `icon.png` for `src/app` and `docs/pictures`.
- No volume or brightness: HyprWin does both (extension `volume` and `bright` taken out).

## Waiting for the owner

- Making the repository public, then the first release: `gh workflow run release.yml`. Private until the owner says so; AUI stays private.


## Queue

1. Try what was built but never tried: setting a wallpaper, resolution, dark mode, services, removing a startup program (all of them
   change the owner's PC, so rather with them), Search Selected Text, winget install, run as administrator.
2. What the owner finds while using it: this goes first.
3. More ideas of its own.
4. Live glass, once it no longer hides the launcher from OBS and screenshots.

## For the owner to decide

- The tray icon is a magnifying glass: AUI takes only symbols there. Our own picture would be a request.
- Whether HyprWin covers window halves; then the extension `layout` can go.
- Links in descriptions were seen, not clicked.
- Symbols: only those of `symbols.txt` are built in. AUI could read all of them from a file at run time; that would be a request.
- `./dev.ps1 install` has not been run for real here: Glint in daily use is still the one in `build/release`. The installer was
  tried in a folder of its own: first install, update, uninstall.

## Waiting for AUI

- Not blocking: `searchable` and a `Section` that expands.
