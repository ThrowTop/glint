# Command line

`glint.exe` for other programs and scripts. The running Glint does what is asked; when none runs, one is started for it.

| Command | Does |
| --- | --- |
| `glint.exe` | Starts Glint, or opens it when it is running |
| `glint.exe --query "c "` | Opens it with this typed |
| `glint.exe --toggle` | Closes it when it is open and has the focus, otherwise opens it or gives it the focus |
| `glint.exe --toggle --query "c "` | The same with this typed. When it is open with something else typed, this replaces it |
| `glint.exe --run "Left Half"` | Does what the command or program of this name does without opening Glint, as `glint.hotkey` with `run` in `config.lua` |
| `glint.exe --pick` | Shows the list on the standard input and writes what is chosen to the standard output: see below |
| `glint.exe --help` | Shows the usage |

## Exit codes

| Code | Means |
| --- | --- |
| 0 | Done, or chosen |
| 1 | `--pick`: nothing chosen. Escape, another window in front, another request to Glint, or Glint ended |
| 2 | An error, with a message on the standard error: wrong options, no command of this name, one that did not work, or a list that is empty or cannot be read |

What an extension's command goes on to do after it has begun is not part of the answer.

## Waiting for it

Glint has no console, so shells do not all wait for it:

- cmd: files (`.bat`), pipes (`dir /b | glint.exe --pick`) and `for /f` wait. Alone at the prompt, also with `<` or `>`, it needs `start /wait "" glint.exe --run "Left Half"`, then `%ERRORLEVEL%` is right.
- PowerShell, old and new, waits only when something follows in the pipeline: `$x = ... | glint.exe --pick | Write-Output`, or
  `glint.exe --run "Left Half" | Out-Null`. Then `$LASTEXITCODE` is right. Without it `$x` stays empty.

When no Glint runs, `--query` and `--toggle` become the one that stays, so whoever waits for them waits until it ends; `--run`
and `--pick` start one of its own and end. One that an elevated program starts is elevated too, so start Glint before.

## Picking from a list

```powershell
$branch = git branch --format '%(refname:short)' | glint.exe --pick --prompt "Switch to" | Write-Output
if ($LASTEXITCODE -eq 0) { git switch $branch }

$row = Get-Process | Where-Object MainWindowTitle |
    ForEach-Object { @{ title = $_.MainWindowTitle; subtitle = $_.Path; iconOf = $_.Path; value = $_.Id } } |
    ConvertTo-Json -AsArray | glint.exe --pick --json --prompt "Window" | Write-Output
```

| Option | Does |
| --- | --- |
| `--prompt "Branch"` | Stands in the empty field |
| `--index` | Writes the place in the list, from 0, instead of the text. Empty lines count |
| `--json` | Reads JSON instead of lines |

- Lines: UTF-8, one item each; empty ones are left out. What comes back is the line as it was given.
- JSON: a list of texts, or of objects with the names of an extension's rows: `title`, `subtitle`, `icon` (an image file), `iconOf` (a file
  whose icon it gets), `symbol`, `color`, `accessory`, `selected = true` for the row to begin with, and `value`, which is given back instead of the title.
  Pictures come only from a drive, never from the web or another PC. Other fields are ignored.
- The search is Glint's own, in titles and subtitles. The list keeps its order until something is typed. At most 300 rows show at once; typing
  finds the others.
- The panel opens when the whole list has been read, so the input has to end.
- The latest request counts: another `--pick`, `--query` or shortcut with a query ends this one with 1. The shortcut of the panel and `--toggle` close
  it, as they close the open panel. It also closes when the program that asked ends, or nobody reads its output any more.
- What is in the list is only shown: nothing of it is run, remembered or written anywhere. The choice stays in the `glint.exe` that was asked;
  the running one tells it only the place.
- Limits: 16 MB, 50,000 items, 400 letters shown of one. More is an error, except for the letters. With 5,000 items a letter takes about
  1 ms to search, 14 ms when it is mistyped.
- One item only: no several at once.
- Other letters than English ones: PowerShell reads and writes programs' text in the PC's old code page unless told otherwise. Set
  `[Console]::OutputEncoding = [Text.UTF8Encoding]::new()`, and in Windows PowerShell 5.1 also `$OutputEncoding`, or use `--index`.
  The same goes for `chcp 65001` in cmd.
