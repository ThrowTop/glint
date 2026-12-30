# Measurements

On the owner's PC, 2026-12-26: RTX 4070 SUPER (driver 32.0.16.2147), two monitors 1920 wide. Single short runs while the PC was in use,
good for the size of a number, not for its last digit.

| What | Result |
| --- | --- |
| New Direct3D 11 device | 118 to 153 ms the first time in a process, about 100 ms again |
| Memory of a program with only that device | 51 MB private |
| NVIDIA's thread in every program with a device (`nvwgf2umx.dll`) | about 65 wakeups a second, 0.025% of one core; ends with the device |
| Desktop Duplication, whole monitor | real pixels after 3.4 to 5.7 ms, with a copy to the CPU that glass does not need. The first frame was always black, the second had the picture |
| GDI copy of 900 x 600 | 2.6 to 8.3 ms |
| AUI's settings example, open or minimized | 84 MB private, no measurable CPU time, only NVIDIA's thread awake |
| AUI's conversation example, left alone | about 2% of one core; the reason is not known |
| Reading Windows' app list, 305 entries | 135 to 137 ms, without icons |
| The same with all icons, 64 x 64 | 3.8 to 3.9 s the first time; 172 to 183 ms when nothing changed |
| Starting from the launcher's own files, icons included | 27 to 29 ms, once at the start of the program |
| Loading the saved index, 396 items with the settings pages | 1.8 ms |
| One search over those 396 items | under 0.1 ms, 0.3 ms with a typing mistake |
| Panel, from pressing the shortcut to its first picture on the screen | median 12.8 ms, slowest 16 ms, over 25 openings of the owner's Glint, in turns with 39b05ab: 12.7 ms, and 3a9fc1f: 12.7 ms (2026-12-27). Single runs of 20 differ by 1 to 2 ms with nothing changed, so compare builds only side by side, in turns and with the same shortcut: one key without Alt gives 1 to 2 ms less |
| Panel, from starting `glint.exe --query` to having the keyboard | 25 to 32 ms with Glint running, about 0.23 s without (2026-12-27) |
| Launcher closed, 36 extensions loaded | 0 ms of CPU time in 10 s, 104 MB private (2026-12-27); with 23 of them 71 wakeups a second, NVIDIA's thread about 65 of them (12-26) |
| Finding a file by name on all drives, 437,000 names | about 0.1 s for the first letters after opening, then at once until the panel closes (2026-12-27) |
| A search over those names, alone, letters to answer | the first with reading the saved names 47 ms, then 3 to 22 ms (2026-12-27) |
| The same in CPU time | about 80 ms, and 6 MB on the disk. Without the saved names, or when the journal does not reach back: 0.5 s and about 4 s of CPU time |
| Memory in RAM while a normal search is open, trial copies | 115 MB, 107 MB before typing; with files in the normal search 167 MB. After closing 115 and 119 MB (2026-12-27) |
| Memory of the names of files while they are searched | about 65 bytes a name: 25 MB for the 380,000 of this PC, 170 MB for 2.5 million; freed when the panel closes (2026-12-27) |
| `define`: a letter typed, over 128,000 words, with its 150 rows | median 5.6 ms, slowest 11 ms; the first one 39 ms, with reading the 12 MB (2026-12-27) |
| Memory while `define` is used | about 70 MB more, some 15 MB of it for any list; all but about 10 MB back once the panel is closed |
| How far back NTFS' journal of 32 MB reaches | 40 minutes on C: while much is built here, 23 hours on the laptop, months on D: |
| Panel or settings open, nothing touched | 0 ms of CPU time (2026-12-27) |
| Collecting Lua's garbage and `_heapmin` on closing | gave nothing, so that is not done |

Rows built each time the panel is, and icons read, in trials of 2026-12-30, before and after lists build only the rows near those in sight:

| List | Rows built each time | Icons read |
| --- | --- | --- |
| `f`, 60 files, opened | 60, now 17 (29 the first time) | 65, now 21 |
| `f`, four queries typed quickly, one page down and up | 60, now 17 | 139, now 58 |
| `define`, 150 words | 150, now 17 | |
| `--pick` with 300 entries | 300, now 17 | |

Memory on the laptop, real keys, 2026-12-27, each thing done 12 times in a new trial copy: private bytes / private working set in MB. The
second is what Task Manager shows. On the Iris Xe the graphics memory is part of both; on NVIDIA it is not, but the driver keeps memory of its own.

| What | Open, first time | Open, 12th time | Closed after it |
| --- | --- | --- | --- |
| Just started | | | 94 / 60 |
| Opened and closed 100 times | | | 117 / 88, level |
| A normal search | 137 / 107 | 144 / 115 | 144 / 115 |
| `c`, 60 pictures and 60 texts | 140 / 110 | 151 / 121 | 150 / 120 |
| `shots`, 80 pictures | 222 / 189 | 236 / 204 | 211 / 179; AUI frees the pictures at the next opening |
| `define` | 165 / 135 | 176 / 146 | 163 / 133 |
| Preview | 149 / 119 | 152 / 122 | 152 / 122 |
| Settings window | 132 / 102 | 135 / 105 | 135 / 105 |
| `f`, 40 different searches, scrolled through | | | 225 / 183, level from the 16th on |
| `f` with 2.5 million names | 263 / 233 | | 154 / 122 |

Just started on this PC: 102 / 40. Of the 102, the 72 Lua states take 9, the heap 21 to 23, NVIDIA's memory for writing 16, data in
programs' files that is mostly never touched 35. In a normal search NVIDIA's driver takes about 50 more for some seconds; almost none of it is in RAM.

On the owner's laptop (i7-1260P, Iris Xe, 1920 x 1080 at 60 Hz, plugged in), PresentMon, 2026-12-27. Typing eight letters, 25 rows down,
erasing, twice:

| Settings | Between pictures, median / slowest 5% | GPU time per picture | CPU time in about 14 s |
| --- | --- | --- | --- |
| Glass | 16.7 / 17 to 18 ms | 1.6 to 4.2 ms | 0.65 to 0.75 s |
| No glass | 16.7 / 17 to 18 ms | 1.3 to 3.1 ms | 0.63 to 0.69 s |
| No glass, blur 50 | 16.7 / 17 to 18 ms | 1.3 to 3.2 ms | 0.75 s |
| Glass, no animations | only about a third of the pictures | 2.5 to 4.7 ms | 0.25 s |
| No glass, no animations | only about a third of the pictures | 1.5 to 3.4 ms | 0.23 to 0.30 s |

It opens there in 24 to 54 ms. The first time, while all icons are read, once in 0.4 s and once in 0.6 s.

Flow Launcher 2.1.4 closed, with the owner's settings: 204 to 219 MB private, 328 modules, about 0.04% of one core. It keeps a
keyboard hook, listens to every window that moves (Dialog Jump) and updates its clock every second.

For comparison, from its own notes: snag, drawn on the CPU and not running before, shows its picture 23 ms after its process starts.
