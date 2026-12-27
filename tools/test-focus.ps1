<#
.SYNOPSIS
Does typing go to the panel whenever it is asked for? A trial copy runs on the real desktop, as only there a window can come to the
front, and a small window of this script takes the focus from it. Begins after 8 s (-Idle) without input, takes about a minute and
stops as soon as somebody uses the PC. Keys are sent only while a window of the trial copy is in front.

.EXAMPLE
./tools/test-focus.ps1
Says for each way of asking how often the panel was in front with the keyboard's focus. Fails when it was not always.

.EXAMPLE
./tools/test-focus.ps1 -Only click
Only the ways with this in their name, for a short pause of whoever uses the PC.
#>
param([int]$Times = 4, [int]$Wait = 600, [int]$Idle = 8, [string]$Only = '', [string]$Program = (Join-Path (Split-Path $PSScriptRoot) 'build/release/glint.exe'))

$ErrorActionPreference = 'Stop'
$place = Join-Path $env:TEMP 'glint-focus-program'
$data = Join-Path $env:TEMP 'glint-focus'
New-Item -ItemType Directory -Force -Path $place, $data | Out-Null
Copy-Item -LiteralPath $Program -Destination $place -Force
Copy-Item -LiteralPath (Join-Path (Split-Path $Program) 'extensions') -Destination $place -Recurse -Force
Set-Content -LiteralPath (Join-Path $data 'config.lua') -Value 'glint.settings.hotkey = "f24"'
Add-Type -ReferencedAssemblies 'System.Console', 'System.Runtime', 'System.Collections', 'System.Threading', 'System.Threading.Thread', 'System.Diagnostics.Process', 'System.ComponentModel.Primitives' @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.Runtime.InteropServices; using System.Text; using System.Threading;
public static class Focus {
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr window; public uint message; public IntPtr first, second; public uint time; public POINT at; }
    [StructLayout(LayoutKind.Sequential)] struct GUI { public int size, flags; public IntPtr active, focus, capture, menu, move, caret; public RECT rect; }
    [StructLayout(LayoutKind.Sequential)] struct LAST { public uint size, time; }
    [StructLayout(LayoutKind.Sequential)] struct KEY { public uint type, gap; public ushort key, scan; public uint flags, time; public IntPtr extra; public long rest; }
    [StructLayout(LayoutKind.Sequential)] struct MOUSE { public uint type, gap; public int x, y; public uint data, flags, time; public IntPtr extra; }
    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out RECT rect);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowExW(IntPtr parent, IntPtr after, string type, string title);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateWindowExW(uint more, string type, string title, uint style, int x, int y, int width, int height, IntPtr parent, IntPtr menu, IntPtr instance, IntPtr data);
    [DllImport("user32.dll")] static extern bool DestroyWindow(IntPtr window);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr window, int how);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr window, int attribute, out int value, int size);
    [DllImport("user32.dll")] static extern bool AllowSetForegroundWindow(uint process);
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread, ref GUI info);
    [DllImport("user32.dll")] static extern bool GetCursorPos(out POINT at);
    [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LAST last);
    [DllImport("user32.dll")] static extern bool PeekMessageW(out MSG message, IntPtr window, uint from, uint to, uint how);
    [DllImport("user32.dll")] static extern bool TranslateMessage(ref MSG message);
    [DllImport("user32.dll")] static extern IntPtr DispatchMessageW(ref MSG message);
    [DllImport("user32.dll", EntryPoint = "SendInput")] static extern uint SendKey(uint count, KEY[] inputs, int size);
    [DllImport("user32.dll", EntryPoint = "SendInput")] static extern uint SendMouse(uint count, MOUSE[] inputs, int size);

    [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);

    static IntPtr panel, thief, receiver;
    static uint id, ours;
    static int idle;
    static POINT pointer;
    static string program, only;

    static uint LastInput() { var last = new LAST { size = 8 }; GetLastInputInfo(ref last); return last.time; }
    static void Mark() { ours = (uint)Environment.TickCount; }
    static void Pump(int time) {
        var watch = Stopwatch.StartNew();
        do {
            MSG message;
            while (PeekMessageW(out message, IntPtr.Zero, 0, 0, 1)) { TranslateMessage(ref message); DispatchMessageW(ref message); }
            POINT now; GetCursorPos(out now);
            // What this script and Glint send is input too, soon after each step.
            int late = (int)(LastInput() - ours);
            if (now.X != pointer.X || now.Y != pointer.Y || late > 500)
                throw new Exception("Somebody uses the PC: the pointer went " + (now.X - pointer.X) + "," + (now.Y - pointer.Y) + ", input after " + late + " ms");
            Thread.Sleep(2);
        } while (watch.ElapsedMilliseconds < time);
    }
    // Windows lets the program come to the front that made the last input: a movement by nothing.
    static void Steal() {
        Input();
        SetForegroundWindow(thief);
    }
    static void Input() { Mark(); SendMouse(1, new[] { new MOUSE { flags = 1 } }, Marshal.SizeOf(typeof(MOUSE))); }
    static bool OfGlint(IntPtr window) { uint process; GetWindowThreadProcessId(window, out process); return process == id; }
    static void Key(ushort key, ushort letter) {
        for (uint up = 0; up <= 2; up += 2) {
            if (!OfGlint(GetForegroundWindow())) throw new Exception("No window of the trial copy is in front, so no key is sent");
            Mark();
            SendKey(1, new[] { new KEY { type = 1, key = key, scan = letter, flags = up | (letter != 0 ? 4u : 0) } }, Marshal.SizeOf(typeof(KEY)));
        }
    }
    static void Post(uint message) { Mark(); PostMessageW(receiver, message, IntPtr.Zero, IntPtr.Zero); }
    // Windows gives the right to the front with the key.
    static void Press() { AllowSetForegroundWindow(id); Post(0x0312); }
    static void Start(string arguments) {
        Mark();
        using (var second = Process.Start(new ProcessStartInfo(program, arguments) { UseShellExecute = false }))
            for (int i = 0; i < 200 && !second.HasExited; ++i) Pump(5);
        Mark();
    }
    static string State() {
        if (!IsWindowVisible(panel)) return "closed";
        if (GetForegroundWindow() != panel) return "open behind";
        uint process; var info = new GUI(); info.size = Marshal.SizeOf(typeof(GUI));
        GetGUIThreadInfo(GetWindowThreadProcessId(panel, out process), ref info);
        return info.focus == panel ? "focused" : "in front without the keyboard";
    }
    static double Opens() {
        var watch = Stopwatch.StartNew();
        Press();
        for (int cloaked = 1; watch.ElapsedMilliseconds < 1000;)
            if (IsWindowVisible(panel) && DwmGetWindowAttribute(panel, 14, out cloaked, 4) == 0 && cloaked == 0) break;
        return watch.Elapsed.TotalMilliseconds;
    }
    static void Close() {
        for (int i = 0; i < 6 && IsWindowVisible(panel); ++i) { PostMessageW(panel, 0x0100, (IntPtr)0x1B, (IntPtr)1); Pump(60); }
    }
    static bool Case(string name, int times, Func<int, string> each) {
        if (!name.Contains(only)) return true;
        var seen = new SortedDictionary<string, int>();
        for (int i = 0; i < times; ++i) { string state = each(i); int count; seen.TryGetValue(state, out count); seen[state] = count + 1; }
        var text = new List<string>();
        foreach (var one in seen) text.Add(one.Value + " " + one.Key);
        bool good = seen.Count == 1 && seen.ContainsKey("focused");
        Console.WriteLine((good ? "ok    " : "FAIL  ") + name + ": " + string.Join(", ", text));
        return good;
    }

    public static string Run(string file, int times, int patience, string part, int pause) {
        SetProcessDpiAwarenessContext(new IntPtr(-4));
        program = file;
        only = part; idle = pause;
        string failed = null;
        var thread = new Thread(() => { try { Work(times, patience); } catch (Exception error) { failed = error.Message; } });
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start(); thread.Join();
        return failed;
    }

    static void Work(int times, int patience) {
        var waited = Stopwatch.StartNew();
        while ((uint)Environment.TickCount - LastInput() < idle) {
            if (waited.Elapsed.TotalSeconds > patience) throw new Exception("The PC was in use all the time");
            Thread.Sleep(200);
        }
        GetCursorPos(out pointer);
        Mark();
        IntPtr before = GetForegroundWindow();
        var glint = Process.Start(new ProcessStartInfo(program, "--background") { UseShellExecute = false });
        id = (uint)glint.Id;
        try {
            for (int i = 0; i < 100 && (panel == IntPtr.Zero || receiver == IntPtr.Zero); ++i) {
                Pump(50);
                receiver = FindWindowExW(new IntPtr(-3), IntPtr.Zero, "glint.trial.shortcut", null);
                EnumWindows((window, data) => {
                    var text = new StringBuilder(64); GetWindowTextW(window, text, 64);
                    RECT rect; GetWindowRect(window, out rect);
                    if (OfGlint(window) && rect.R - rect.L > 100) {
                        if (text.ToString() == "Glint") panel = window;
                    }
                    return true;
                }, IntPtr.Zero);
            }
            if (panel == IntPtr.Zero || receiver == IntPtr.Zero) throw new Exception("The trial copy has no window");
            thief = CreateWindowExW(0x80, "EDIT", "Takes the focus", 0x00CF0000, 40, 40, 260, 120, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
            ShowWindow(thief, 4);
            Pump(1200); // the first index
            Action away = () => { Close(); Steal(); Pump(120); };
            bool good = true;
            good &= Case("its shortcut", times, i => { away(); Press(); Pump(350); return State(); });
            var took = new List<double>();
            good &= Case("opening time", times * 5, i => { away(); took.Add(Opens()); Pump(250); return State(); });
            took.Sort();
            if (took.Count > 0) Console.WriteLine("      median " + took[took.Count / 2].ToString("n1") + " ms, slowest " + took[took.Count - 1].ToString("n1") + " ms");
            // Then the program that was used meanwhile has the right to the front.
            good &= Case("its shortcut, late", times, i => { away(); Post(0x0312); Pump(350); return State(); });
            // As when the shortcut's keys are let go before the panel is there.
            good &= Case("its shortcut, input elsewhere while it opens", times * 4, i => { away(); Press(); Thread.Sleep(i * 2); Input(); Pump(350); return State(); });
            good &= Case("another window takes the focus, then the shortcut", times, i => { Steal(); Pump(200); Post(0x0312); Pump(350); return State(); });
            good &= Case("another window takes the focus while it opens, then the shortcut", times * 3, i => {
                away(); Post(0x0312); Pump(i * 5); Steal(); Pump(250); Post(0x0312); Pump(350); return State(); });
            good &= Case("and once more, closed and opened", times, i => { Close(); Pump(50); Post(0x0312); Pump(350); return State(); });
            good &= Case("started again", times, i => { away(); Post(0x8001); Pump(350); return State(); });
            good &= Case("--query", times, i => { away(); Start("--query \"qz\""); Pump(350); return State(); });
            good &= Case("--toggle", times, i => { away(); Start("--toggle"); Pump(350); return State(); });
            Func<int, string> typed = i => {
                Pump(350);
                if (State() != "focused") return State();
                foreach (char letter in "qz") Key(0, letter);
                Pump(150);
                Start("--toggle --query \"qz\""); Pump(250); // closes only what has just this typed
                return IsWindowVisible(panel) ? "typing went elsewhere" : "focused";
            };
            good &= Case("typed text", times, i => { away(); Press(); return typed(0); });
            // Without any click, each way once in turn. The query brings the first letter, or both are typed.
            good &= Case("lost to another window, opened again, typed text", times * 3, i => {
                away(); Press(); Pump(350); Steal(); Pump(200); Close();
                if (i % 3 == 0) Press(); else Start(i % 3 == 1 ? "--query \"w\"" : "--toggle");
                Pump(350);
                if (State() != "focused") return State();
                foreach (char letter in i % 3 == 1 ? "z" : "wz") Key(0, letter);
                Pump(150);
                Start("--toggle --query \"wz\""); Pump(250);
                return IsWindowVisible(panel) ? "typing went elsewhere" : "focused";
            });
            // On the magnifying glass.
            Action click = () => {
                away(); Press(); Pump(350);
                RECT rect; GetWindowRect(panel, out rect);
                float scale = GetDpiForWindow(panel) / 96f;
                IntPtr at = (IntPtr)((int)(120 * scale) << 16 | (int)((rect.R - rect.L) / 2 - 307 * scale));
                PostMessageW(panel, 0x0201, (IntPtr)1, at); Pump(30); PostMessageW(panel, 0x0202, IntPtr.Zero, at); Pump(60);
            };
            good &= Case("a click beside the field, then typed text", times, i => { click(); return typed(0); });
            good &= Case("a click beside the field, another window, opened again, then typed text", times, i => {
                click(); Steal(); Pump(200); Close(); Press(); return typed(0); });
            Close();
            if (!good) throw new Exception("Typing does not always go to the panel");
        } finally {
            glint.Kill(); glint.WaitForExit(5000);
            if (thief != IntPtr.Zero) {
                if (GetForegroundWindow() == thief || GetForegroundWindow() == IntPtr.Zero) SetForegroundWindow(before);
                DestroyWindow(thief);
            }
        }
    }
}
'@
$before = $env:GLINT_DATA
$env:GLINT_DATA = $data
try { $failed = [Focus]::Run((Join-Path $place 'glint.exe'), $Times, $Wait, $Only, $Idle * 1000) } finally { $env:GLINT_DATA = $before }
if ($failed) { throw $failed }
