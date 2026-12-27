# Command line

`glint.exe` for other programs and scripts. The running Glint does what is asked; when none runs, one is started for it.

| Command | Does |
| --- | --- |
| `glint.exe` | Starts Glint, or opens it when it is running |
| `glint.exe --query "c "` | Opens it with this typed |
| `glint.exe --toggle` | Closes it when it is open, otherwise opens it |
| `glint.exe --toggle --query "c "` | The same with this typed. When it is open with something else typed, this replaces it |
| `glint.exe --run "Left Half"` | Does what the command or program of this name does without opening Glint, as `glint.hotkey` with `run` in `config.lua` |
| `glint.exe --help` | Shows the usage |

## Exit codes

| Code | Means |
| --- | --- |
| 0 | Done |
| 2 | An error, with a message on the standard error: wrong options, no command of this name, or one that did not work |

What an extension's command goes on to do after it has begun is not part of the answer.

## Waiting for it

Glint has no console, so shells do not all wait for it:

- cmd: files (`.bat`) wait. At the prompt it needs `start /wait "" glint.exe --run "Left Half"`, then `%ERRORLEVEL%` is right.
- PowerShell waits only when the output goes somewhere: `glint.exe --run "Left Half" | Out-Null`, then `$LASTEXITCODE` is right.

When no Glint runs, `--query` and `--toggle` become the one that stays, so whoever waits for them waits until it ends; `--run`
starts one of its own and ends. One that an elevated program starts is elevated too, so start Glint before.
