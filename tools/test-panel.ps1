<#
.SYNOPSIS
Shows the running launcher's panel, gives it keys and saves pictures of it, all with messages to its window: no real
input, no picture of the screen, and the focus stays where it is. Starts the launcher again after taking pictures.

.EXAMPLE
./tools/test-panel.ps1 -Out C:/temp/panel -Steps 'note', '{down}', '{right}'
Saves panel-0.png as it opens and one more after each step. A step is text or one of {up} {down} {left} {right} {enter}
{esc} {back}.

.EXAMPLE
./tools/test-panel.ps1 -Measure 30
Opens and closes the panel 30 times: milliseconds from asking for it to it being on the screen.
#>
param([string]$Out, [string[]]$Steps = @(), [int]$Wait = 500, [switch]$KeepOpen, [int]$Measure)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Panel {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    delegate bool Each(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr parent, IntPtr after, string type, string title);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr first, IntPtr second);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out RECT rect);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr value);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr window, int attribute, out int value, int size);
    public static double Open(IntPtr receiver, IntPtr window) {
        var watch = System.Diagnostics.Stopwatch.StartNew();
        PostMessageW(receiver, 0x8001, IntPtr.Zero, IntPtr.Zero);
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

$keys = @{ '{up}' = 0x26; '{down}' = 0x28; '{left}' = 0x25; '{right}' = 0x27; '{enter}' = 0x0D; '{esc}' = 0x1B; '{back}' = 0x08 }
$receiver = [Panel]::FindWindowExW([IntPtr]-3, [IntPtr]::Zero, 'launcher.shortcut', [NullString]::Value)
if ($Measure) {
    # One that is open would count as opened at once.
    [Panel]::PostMessageW($window, 0x0100, 0x1B, 1) | Out-Null
    Start-Sleep -Milliseconds 400
    $times = foreach ($i in 1..$Measure) {
        [Panel]::Open($receiver, $window)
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
[Panel]::PostMessageW($receiver, 0x8001, 0, 0) | Out-Null
Start-Sleep -Milliseconds $Wait
Save-Panel 0
$number = 0
foreach ($step in $Steps) {
    if ($keys.ContainsKey($step)) {
        [Panel]::PostMessageW($window, 0x0100, $keys[$step], 1) | Out-Null
        [Panel]::PostMessageW($window, 0x0101, $keys[$step], [IntPtr]0xC0000001L) | Out-Null
    } else {
        # Letters come after a key going down, as from a keyboard: Shift, which types nothing.
        [Panel]::PostMessageW($window, 0x0100, 0x10, 1) | Out-Null
        foreach ($letter in $step.ToCharArray()) { [Panel]::PostMessageW($window, 0x0102, [int]$letter, 1) | Out-Null }
    }
    Start-Sleep -Milliseconds $Wait
    Save-Panel (++$number)
}
# A pictured window is asked to paint without end once it is hidden (AUI's docs/aui-notes.md, launcher).
if (-not $KeepOpen) {
    $process | Stop-Process -Force
    $process | Wait-Process -Timeout 10
    Start-Process -FilePath $program
}
