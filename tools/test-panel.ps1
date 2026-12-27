<#
.SYNOPSIS
Opens the running launcher's panel by pressing Alt+Space, gives it keys and saves pictures of it. The keys
are real and pressed only while the panel has the focus; the pictures come from its window, not from the screen.

.EXAMPLE
./tools/test-panel.ps1 -Out C:/temp/panel -Steps 'note', '{down}', '{right}'
Saves panel-0.png as it opens and one more after each step. A step is text or one of {up} {down} {left} {right} {enter}
{esc} {back} {tab}, also as {ctrl+shift+c}. After a "_" no picture is
taken, and {wait 800} only waits.

.EXAMPLE
./tools/test-panel.ps1 -Measure 30
Opens and closes the panel 30 times: milliseconds from asking for it to it being on the screen.
#>
param([string]$Out, [string[]]$Steps = @(), [int]$Wait = 500, [int]$Measure)

$ErrorActionPreference = 'Stop'
$Steps = $Steps -split ',' # started with -File, they come as one text
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Panel {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out RECT rect);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr window, int attribute, out int value, int size);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, IntPtr extra);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern short VkKeyScanW(char letter);
    [DllImport("user32.dll", SetLastError = true)] static extern uint SendInput(uint count, INPUT[] inputs, int size);
    [StructLayout(LayoutKind.Sequential)] struct INPUT { public uint type, gap; public ushort key, scan; public uint flags, time; public IntPtr extra; public long rest; }
    static void Send(IntPtr window, ushort key, ushort scan, uint flags) {
        if (GetForegroundWindow() != window) throw new Exception("The panel has lost the focus");
        var input = new INPUT { type = 1, key = key, scan = scan, flags = flags };
        SendInput(1, new[] { input }, Marshal.SizeOf(typeof(INPUT)));
    }
    public static void Type(IntPtr window, string text) {
        foreach (char letter in text) { Send(window, 0, letter, 4); Send(window, 0, letter, 6); }
    }
    public static void Key(IntPtr window, ushort[] keys) {
        foreach (var key in keys) Send(window, key, 0, 0);
        Array.Reverse(keys);
        foreach (var key in keys) keybd_event((byte)key, 0, 2, IntPtr.Zero);
    }
    // Pressed for real: Windows gives the focus only to a program that has just been given input.
    public static void Press() {
        keybd_event(0x12, 0, 0, IntPtr.Zero);
        keybd_event(0x20, 0, 0, IntPtr.Zero);
        keybd_event(0x20, 0, 2, IntPtr.Zero);
        keybd_event(0x12, 0, 2, IntPtr.Zero);
    }
    public static double Open(IntPtr window) {
        var watch = System.Diagnostics.Stopwatch.StartNew();
        Press();
        while (watch.ElapsedMilliseconds < 2000) {
            int cloaked = 1;
            if (IsWindowVisible(window) && DwmGetWindowAttribute(window, 14, out cloaked, 4) == 0 && cloaked == 0)
                return watch.Elapsed.TotalMilliseconds;
        }
        return -1;
    }
    public static IntPtr Find(uint wanted) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((window, data) => {
            uint process; GetWindowThreadProcessId(window, out process);
            var text = new StringBuilder(64); GetWindowTextW(window, text, 64);
            RECT rect; GetWindowRect(window, out rect); // the tray icon's window has the same title, and no size
            if (process == wanted && text.ToString() == "Launcher" && rect.R - rect.L > 100) { found = window; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@
[Panel]::SetProcessDpiAwarenessContext([IntPtr]-4) | Out-Null
$program = Join-Path (Split-Path $PSScriptRoot) 'build\release\launcher.exe'
$process = Get-Process launcher -ErrorAction SilentlyContinue | Where-Object Path -EQ $program | Select-Object -First 1
if (-not $process) { throw 'The launcher does not run: ./dev.ps1 launch' }
for ($i = 0; $i -lt 100; ++$i) {
    $window = [Panel]::Find($process.Id)
    if ($window -ne [IntPtr]::Zero) { break }
    Start-Sleep -Milliseconds 100
}
if ($window -eq [IntPtr]::Zero) { throw 'The panel has no window' }

function Save-Panel([int]$Number) {
    $rect = New-Object Panel+RECT
    [Panel]::GetWindowRect($window, [ref]$rect) | Out-Null
    $bitmap = New-Object Drawing.Bitmap ($rect.R - $rect.L), ($rect.B - $rect.T)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $graphics.GetHdc()
    [Panel]::PrintWindow($window, $dc, 2) | Out-Null
    $graphics.ReleaseHdc($dc)
    $bitmap.Save("$Out-$Number.png")
    "$Out-$Number.png $($bitmap.Width)x$($bitmap.Height) at $($rect.L),$($rect.T) visible=$([Panel]::IsWindowVisible($window))"
}

$keys = @{ space = 0x20;  up = 0x26; down = 0x28; left = 0x25; right = 0x27; enter = 0x0D; esc = 0x1B; back = 0x08; tab = 0x09; f1 = 0x70
    ctrl = 0x11; shift = 0x10; alt = 0x12; home = 0x24; end = 0x23; pageup = 0x21; pagedown = 0x22 }
# From the beginning: one that is open is closed first.
for ($i = 0; $i -lt 10 -and [Panel]::IsWindowVisible($window); ++$i) {
    [Panel]::PostMessageW($window, 0x0100, 0x1B, 1) | Out-Null
    Start-Sleep -Milliseconds 400
}
if ($Measure) {
    $times = foreach ($i in 1..$Measure) {
        [Panel]::Open($window)
        Start-Sleep -Milliseconds 300
        [Panel]::PostMessageW($window, 0x0100, 0x1B, 1) | Out-Null
        Start-Sleep -Milliseconds 400
    }
    $sorted = @($times | Sort-Object)
    '{0} openings: first {1:n1} ms, median {2:n1} ms, slowest {3:n1} ms' -f
        $Measure, $times[0], $sorted[[int][math]::Floor($Measure / 2)], $sorted[-1]
    return
}
if (-not $Out) { throw 'Give -Out or -Measure' }
[Panel]::Press()
Start-Sleep -Milliseconds $Wait
Save-Panel 0
$number = 0
foreach ($step in $Steps) {
    $quiet = $step.StartsWith('_')
    if ($quiet) { $step = $step.Substring(1) }
    if ($step -match '^\{wait (\d+)\}$') { Start-Sleep -Milliseconds $Matches[1]; continue }
    if ($step -match '^\{(.+)\}$') {
        [Panel]::Key($window, [uint16[]]@($Matches[1] -split '\+' | ForEach-Object {
            if ($keys.ContainsKey($_)) { $keys[$_] } else { [int][char]$_.ToUpper() } }))
    } else {
        [Panel]::Type($window, $step)
    }
    if ($quiet) { Start-Sleep -Milliseconds 40; continue }
    Start-Sleep -Milliseconds $Wait
    Save-Panel (++$number)
}
