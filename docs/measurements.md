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
| Panel, from pressing the shortcut to its first picture on the screen, 36 extensions loaded | median 11 ms, slowest 13 ms, over 20 openings (2026-12-27) |
| Launcher closed, 36 extensions loaded | 0 ms of CPU time in 10 s, 104 MB private (2026-12-27); with 23 of them 71 wakeups a second, NVIDIA's thread about 65 of them (12-26) |
| Finding a file by name on all drives | about 0.6 s to read them the first time, then at once until the panel closes |
| The same in CPU time | 4 to 4.6 s over 8 threads for each opening that searches files, the largest cost there is |
| Panel or settings open, nothing touched | 0 ms of CPU time (2026-12-27) |
| Memory after a file search, closed again | about 145 MB private, 84 MB before it. Collecting Lua's garbage and `_heapmin` on closing gave nothing, so that is not done |

Flow Launcher 2.1.4 closed, with the owner's settings: 204 to 219 MB private, 328 modules, about 0.04% of one core. It keeps a
keyboard hook, listens to every window that moves (Dialog Jump) and updates its clock every second.

For comparison, from its own notes: snag, drawn on the CPU and not running before, shows its picture 23 ms after its process starts.
