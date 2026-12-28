<#
.SYNOPSIS
Pictures of the panel without disturbing whoever uses the PC: a trial copy of the launcher runs on a desktop of its own
that is never shown, with its own data, and gets its keys as messages to its window. No real key or click, no focus taken.
The one in use goes on. What would open a program, file or address is only written to opened.txt in its data. All else
is real: do not press Enter on what changes something.

Once closed, by an action too, it does not open again there: start another. {ctrl+g} holds Ctrl for one key.
A letter right after a key that was handled is lost, so send it twice. Times are not those of the real screen (test-panel.ps1).

.EXAMPLE
./tools/trial-panel.ps1 -Out C:/temp/panel -Steps 'note', '{down}', '{f1}'
Saves panel-0.png as it opens and one more after each step. After a "_" no picture is taken, and {wait 800} only waits.

.EXAMPLE
./tools/trial-panel.ps1 -Out C:/temp/panel -Steps '_env', '{burst 8}{back}'
Saves 8 pictures one after the other, about 30 ms apart, right after the key: panel-1-0.png, panel-1-1.png and so on.

.EXAMPLE
./tools/trial-panel.ps1 -Out C:/temp/settings -Window settings -Size 480,360
Pictures of the settings window instead, at this size. {click 90,120} clicks in it, {point 90,120} only moves
there, and {press 90,120} presses without letting go, so a button does nothing. In the panel that counts only when the real pointer has moved too, because it asks Windows where that is. {wheel -5} scrolls down.
In the panel's own trial {settings} goes on with that window, once a key has opened it.
{environment} tells it, and nobody else, that the environment variables have changed.

.EXAMPLE
./tools/trial-panel.ps1 -Out C:/temp/panel -Steps '{run cmd /c glint.exe --pick < C:\temp\list.txt > C:\temp\chosen.txt}', '{down}', '_{enter}'
Runs a command on that desktop without waiting for it; glint.exe in it is the trial copy.

.EXAMPLE
./tools/trial-panel.ps1 -Out C:/temp/panel -Steps '{start --query "c "}'
Starts it once more while it runs, as another program would. -Arguments are for the first start, but what that opens closes at
once, because no window here can have the focus. The clipboard is neither read nor written.
#>
param([Parameter(Mandatory)][string]$Out, [string[]]$Steps = @(), [int]$Wait = 500,
    [ValidateSet('panel', 'settings')][string]$Window = 'panel', [int[]]$Size,
    [string]$Data = (Join-Path $env:TEMP 'glint-trial'), [string]$Program, [string]$Arguments)

$ErrorActionPreference = 'Stop'
$Out = [IO.Path]::GetFullPath($Out)
# A copy, so that a build is not kept from replacing it.
if (-not $Program) {
    $built = Join-Path (Split-Path $PSScriptRoot) 'build/release'
    $place = Join-Path $env:TEMP 'glint-trial-program'
    New-Item -ItemType Directory -Force -Path $place, $Data | Out-Null
    Copy-Item -LiteralPath (Join-Path $built 'glint.exe') -Destination $place -Force
    if (Test-Path "$place/extensions") { Remove-Item -LiteralPath "$place/extensions" -Recurse -Force }
    Copy-Item -LiteralPath (Join-Path $built 'extensions') -Destination $place -Recurse
    $Program = Join-Path $place 'glint.exe'
}
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies (@('System.Drawing.Common', 'System.Drawing.Primitives', 'System.Runtime', 'System.Console',
    'System.Collections', 'System.Threading', 'System.Threading.Thread', 'System.ComponentModel.Primitives',
    'System.Private.Windows.GdiPlus', 'System.Private.Windows.Core', 'System.Text.RegularExpressions')) @'
using System; using System.Collections.Generic; using System.Drawing; using System.Runtime.InteropServices; using System.Text;
using System.Text.RegularExpressions; using System.Threading;
public static class Trial {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct STARTUPINFO {
        public int size; public string reserved, desktop, title; public int x, y, width, height, columns, lines, fill, flags;
        public short show, more; public IntPtr moreData, input, output, error; }
    [StructLayout(LayoutKind.Sequential)] struct PROCESS { public IntPtr process, thread; public int processId, threadId; }
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktopW(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32.dll", SetLastError = true)] static extern bool SetThreadDesktop(IntPtr desktop);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, Each each, IntPtr data);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern bool CreateProcessW(string program, StringBuilder line, IntPtr process, IntPtr thread, bool inherit, uint flags, IntPtr environment, string folder, ref STARTUPINFO start, out PROCESS made);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr process, uint code);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out uint code);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint time);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out RECT rect);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, IntPtr process);
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] static extern bool AttachThreadInput(uint from, uint to, bool attach);
    [DllImport("user32.dll")] static extern bool SetKeyboardState(byte[] state);

    // With Ctrl, Alt or Shift: messages do not say that these are held, so the window's thread is given that state.
    static void PressHeld(IntPtr window, string[] parts) {
        var state = new byte[256]; bool alt = false;
        for (int i = 0; i < parts.Length - 1; ++i) {
            if (parts[i] == "alt") alt = true;
            state[parts[i] == "ctrl" ? 0x11 : parts[i] == "alt" ? 0x12 : 0x10] = 0x80;
            state[parts[i] == "ctrl" ? 0xA2 : parts[i] == "alt" ? 0xA4 : 0xA0] = 0x80;
        }
        string last = parts[parts.Length - 1];
        int key = keys.ContainsKey(last) ? keys[last] : last == "space" ? 0x20 : last == "," ? 0xBC : char.ToUpper(last[0]);
        uint mine = GetCurrentThreadId(), its = GetWindowThreadProcessId(window, IntPtr.Zero);
        AttachThreadInput(mine, its, true);
        SetKeyboardState(state);
        PostMessageW(window, alt ? 0x0104u : 0x0100u, (IntPtr)key, (IntPtr)(alt ? 0x20000001 : 1));
        Thread.Sleep(80);
        SetKeyboardState(new byte[256]);
        PostMessageW(window, alt ? 0x0105u : 0x0101u, (IntPtr)key, new IntPtr(unchecked((int)0xC0000001)));
        AttachThreadInput(mine, its, false);
    }
    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr first, string second, uint flags, uint time, out IntPtr result);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr parent, IntPtr after, string type, string title);
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);

    static readonly Dictionary<string, int> keys = new Dictionary<string, int> { {"up", 0x26}, {"down", 0x28}, {"left", 0x25},
        {"right", 0x27}, {"enter", 0x0D}, {"esc", 0x1B}, {"back", 0x08}, {"tab", 0x09}, {"f1", 0x70}, {"home", 0x24},
        {"end", 0x23}, {"pageup", 0x21}, {"pagedown", 0x22} };

    public static string Run(string program, string arguments, string folder, string output, string[] steps, int wait, bool settings, int[] size) {
        SetProcessDpiAwarenessContext(new IntPtr(-4));
        string failed = null;
        // Only a thread without windows can go to another desktop.
        var thread = new Thread(() => {
            try { Work(program, arguments, folder, output, steps, wait, settings, size); } catch (Exception error) { failed = error.Message; }
        });
        thread.Start();
        thread.Join();
        return failed;
    }

    static void Work(string program, string arguments, string folder, string output, string[] steps, int wait, bool settings, int[] size) {
        IntPtr desktop = CreateDesktopW("glint-trial", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
        if (desktop == IntPtr.Zero || !SetThreadDesktop(desktop)) throw new Exception("No desktop: " + Marshal.GetLastWin32Error());
        var start = new STARTUPINFO { desktop = "glint-trial" };
        start.size = Marshal.SizeOf(typeof(STARTUPINFO));
        PROCESS made;
        if (!CreateProcessW(program, new StringBuilder("\"" + program + "\" " + arguments), IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, folder, ref start, out made))
            throw new Exception("It did not start: " + Marshal.GetLastWin32Error());
        try {
            IntPtr window = IntPtr.Zero, other = IntPtr.Zero, receiver = IntPtr.Zero;
            for (int i = 0; i < 100 && (window == IntPtr.Zero || other == IntPtr.Zero || receiver == IntPtr.Zero); ++i) {
                Thread.Sleep(100);
                receiver = FindWindowExW(new IntPtr(-3), IntPtr.Zero, "glint.trial.shortcut", null);
                EnumDesktopWindows(desktop, (found, data) => {
                    var text = new StringBuilder(64); GetWindowTextW(found, text, 64);
                    RECT rect; GetWindowRect(found, out rect);
                    if (rect.R - rect.L > 100 && text.Length > 0 && text.ToString() != "Default IME") {
                        if (text.ToString() == "Glint") window = found; else other = found;
                    }
                    return true;
                }, IntPtr.Zero);
            }
            if (window == IntPtr.Zero) throw new Exception("It has no window");
            Thread.Sleep(1500); // the first index
            PostMessageW(receiver, 0x8001, IntPtr.Zero, IntPtr.Zero); // as a second start does
            Thread.Sleep(Math.Max(wait, 800));
            if (settings) {
                foreach (char letter in "glint settings") PostMessageW(window, 0x0102, (IntPtr)letter, (IntPtr)1);
                Thread.Sleep(400);
                PostMessageW(window, 0x0100, (IntPtr)0x0D, (IntPtr)1);
                window = other;
                Thread.Sleep(800);
                if (size != null && size.Length == 2) SetWindowPos(window, IntPtr.Zero, 0, 0, size[0], size[1], 6);
                Thread.Sleep(wait);
            }
            Save(Take(window), output + "-0.png", window);
            int number = 0;
            foreach (string each in steps) {
                string step = each;
                bool quiet = step.StartsWith("_");
                if (quiet) step = step.Substring(1);
                Match burst = Regex.Match(step, @"^\{burst (\d+)\}");
                if (burst.Success) step = step.Substring(burst.Length);
                Match pause = Regex.Match(step, @"^\{wait (\d+)\}$");
                if (pause.Success) { Thread.Sleep(int.Parse(pause.Groups[1].Value)); continue; }
                Match again = Regex.Match(step, @"^\{start ?(.*)\}$");
                if (again.Success) {
                    var time = System.Diagnostics.Stopwatch.StartNew();
                    PROCESS second;
                    if (!CreateProcessW(program, new StringBuilder("\"" + program + "\" " + again.Groups[1].Value), IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, folder, ref start, out second))
                        throw new Exception("It did not start again: " + Marshal.GetLastWin32Error());
                    uint ended = WaitForSingleObject(second.process, 5000);
                    uint code; GetExitCodeProcess(second.process, out code);
                    Console.WriteLine("The second one " + (ended == 0 ? "ended with " + code + " after " + time.ElapsedMilliseconds + " ms" : "did not end"));
                    if (ended != 0) TerminateProcess(second.process, 0);
                    step = "";
                }
                Match other_ = Regex.Match(step, @"^\{run (.*)\}$");
                if (other_.Success) {
                    PROCESS beside;
                    if (!CreateProcessW(null, new StringBuilder(other_.Groups[1].Value.Replace("glint.exe", program)), IntPtr.Zero, IntPtr.Zero, false, 0x08000000, IntPtr.Zero, folder, ref start, out beside))
                        throw new Exception("It did not start: " + Marshal.GetLastWin32Error());
                    step = "";
                }
                if (step == "{settings}") { window = other; Thread.Sleep(800); step = ""; }
                foreach (Match part in Regex.Matches(step, @"\{([^}]+)\}|[^{]")) {
                    string name = part.Groups[1].Value;
                    if (name == "") PostMessageW(window, 0x0102, (IntPtr)part.Value[0], (IntPtr)1);
                    else if (name == "environment") {
                        // Of the windows on this desktop, so never the one in use.
                        IntPtr answer, watch = FindWindowExW(IntPtr.Zero, IntPtr.Zero, "glint.environment", null);
                        if (watch == IntPtr.Zero || SendMessageTimeoutW(watch, 0x001A, IntPtr.Zero, "Environment", 2, 2000, out answer) == IntPtr.Zero)
                            throw new Exception("It does not hear of the environment");
                    } else if (name.StartsWith("wheel ")) {
                        // This message has its place on the screen.
                        RECT all; GetWindowRect(window, out all);
                        PostMessageW(window, 0x020A, new IntPtr(int.Parse(name.Substring(6)) * 120 << 16),
                            (IntPtr)((all.T + all.B) / 2 << 16 | (all.L + all.R) / 2 & 0xffff));
                    } else if (name.StartsWith("click ") || name.StartsWith("point ") || name.StartsWith("press ")) {
                        string[] at = name.Substring(6).Split(',');
                        IntPtr place = (IntPtr)(int.Parse(at[1]) << 16 | int.Parse(at[0]));
                        PostMessageW(window, 0x0200, IntPtr.Zero, place);
                        if (name.StartsWith("point ")) continue;
                        PostMessageW(window, 0x0201, (IntPtr)1, place);
                        if (name.StartsWith("press ")) continue;
                        Thread.Sleep(50);
                        PostMessageW(window, 0x0202, IntPtr.Zero, place);
                    } else if (name.IndexOf('+') > 0) {
                        PressHeld(window, name.Split('+'));
                    } else {
                        PostMessageW(window, 0x0100, (IntPtr)keys[name], (IntPtr)1);
                        PostMessageW(window, 0x0101, (IntPtr)keys[name], new IntPtr(unchecked((int)0xC0000001)));
                    }
                    if (!burst.Success) Thread.Sleep(30);
                }
                if (burst.Success) {
                    ++number;
                    var watch = System.Diagnostics.Stopwatch.StartNew();
                    var taken = new List<Bitmap>(); var times = new List<long>();
                    for (int i = 0; i < int.Parse(burst.Groups[1].Value); ++i) { times.Add(watch.ElapsedMilliseconds); taken.Add(Take(window)); Thread.Sleep(10); }
                    for (int i = 0; i < taken.Count; ++i) { Console.Write(times[i] + " ms: "); Save(taken[i], output + "-" + number + "-" + i + ".png", window); }
                    Thread.Sleep(wait);
                } else if (!quiet) {
                    Thread.Sleep(wait);
                    Save(Take(window), output + "-" + ++number + ".png", window);
                }
            }
        } finally {
            TerminateProcess(made.process, 0);
            WaitForSingleObject(made.process, 5000);
        }
    }

    static Bitmap Take(IntPtr window) {
        RECT rect; GetWindowRect(window, out rect);
        var bitmap = new Bitmap(rect.R - rect.L, rect.B - rect.T);
        using (var graphics = Graphics.FromImage(bitmap)) {
            IntPtr dc = graphics.GetHdc();
            PrintWindow(window, dc, 2);
            graphics.ReleaseHdc(dc);
        }
        return bitmap;
    }

    static void Save(Bitmap bitmap, string file, IntPtr window) {
        bitmap.Save(file);
        Console.WriteLine(file + " " + bitmap.Width + "x" + bitmap.Height + (IsWindowVisible(window) ? "" : " not visible"));
        bitmap.Dispose();
    }
}
'@
$before = $env:GLINT_DATA
$env:GLINT_DATA = [IO.Path]::GetFullPath($Data)
try { $failed = [Trial]::Run($Program, $Arguments, (Split-Path $Program), $Out, $Steps, $Wait, $Window -eq 'settings', $Size) }
finally { $env:GLINT_DATA = $before }
if ($failed) { throw $failed }
