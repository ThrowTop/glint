# Runs on the laptop's own screen: trial copies of Glint with their own data, keys as messages to their window only.
param([string]$Program = "$env:LOCALAPPDATA\Programs\Glint\glint.exe", [int]$Rounds = 2)
$dir = Split-Path $PSCommandPath
Start-Transcript "$dir\log.txt" -Force | Out-Null
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Text; using System.Drawing; using System.Runtime.InteropServices;
public static class W {
 public struct RECT { public int L,T,R,B; }
 public delegate bool Each(IntPtr w, IntPtr d);
 [DllImport("user32.dll")] public static extern bool EnumWindows(Each e, IntPtr d);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr w, out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr w, StringBuilder t, int n);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr w, out RECT r);
 [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr w, uint m, IntPtr a, IntPtr b);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr w);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr w, IntPtr dc, uint f);
 [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr p, IntPtr a, string c, string t);
 [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr w, int a, out int v, int s);
 public static bool Shown(IntPtr w){ int c=1; return IsWindowVisible(w) && DwmGetWindowAttribute(w,14,out c,4)==0 && c==0; }
 public static IntPtr Find(uint pid){ IntPtr f=IntPtr.Zero; EnumWindows((w,d)=>{ uint p; GetWindowThreadProcessId(w,out p); var t=new StringBuilder(64); GetWindowTextW(w,t,64); RECT r; GetWindowRect(w,out r); if(p==pid&&t.ToString()=="Glint"&&r.R-r.L>100){f=w;return false;} return true;},IntPtr.Zero); return f; }
 public static double Open(IntPtr recv, IntPtr w){ var s=System.Diagnostics.Stopwatch.StartNew(); PostMessageW(recv,0x8001,IntPtr.Zero,IntPtr.Zero); while(s.ElapsedMilliseconds<3000) if(Shown(w)) return s.Elapsed.TotalMilliseconds; return -1; }
 public static void Save(IntPtr w,string f){ RECT r; GetWindowRect(w,out r); using(var b=new Bitmap(r.R-r.L,r.B-r.T)){ using(var g=Graphics.FromImage(b)){ var dc=g.GetHdc(); PrintWindow(w,dc,2); g.ReleaseHdc(dc);} b.Save(f);} }
}
'@
[W]::SetProcessDpiAwarenessContext([IntPtr]-4) | Out-Null
$configs = [ordered]@{ still = 'glint.settings { animations = false }'; glass = 'glint.settings { glass = "static" }'; bare = 'glint.settings { glass = "none", animations = false }' }
$marks = @()
function Mark($c, $p) { $script:marks += [pscustomobject]@{ config = $c; phase = $p; qpc = [Diagnostics.Stopwatch]::GetTimestamp() } }
function Letters($w, $t, $gap) { foreach ($l in $t.ToCharArray()) { [W]::PostMessageW($w, 0x102, [IntPtr][int]$l, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds $gap } }
function Key($w, $k, $n, $gap) { for ($i = 0; $i -lt $n; $i++) { [W]::PostMessageW($w, 0x100, [IntPtr]$k, [IntPtr]1) | Out-Null; [W]::PostMessageW($w, 0x101, [IntPtr]$k, [IntPtr]0xC0000001L) | Out-Null; Start-Sleep -Milliseconds $gap } }
"freq $([Diagnostics.Stopwatch]::Frequency)"
foreach ($c in $configs.Keys) {
  $data = "$dir\data-$c"; New-Item -ItemType Directory -Force $data | Out-Null
  Set-Content "$data\config.lua" $configs[$c]
  $env:GLINT_DATA = $data
  $p = Start-Process $Program -PassThru
  $w = [IntPtr]::Zero
  for ($i = 0; $i -lt 100 -and $w -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 100; $w = [W]::Find($p.Id) }
  $recv = [W]::FindWindowExW([IntPtr]-3, [IntPtr]::Zero, 'glint.trial.shortcut', $null)
  Start-Sleep 4
  $pm = Start-Process "$env:TEMP\presentmon.exe" -PassThru -WindowStyle Hidden -ArgumentList "--process_id $($p.Id) --output_file `"$dir\$c.csv`" --qpc_time --no_console_stats --stop_existing_session --timed 30 --terminate_after_timed"
  Start-Sleep 1.5
  $p.Refresh(); $cpu = $p.TotalProcessorTime.TotalMilliseconds; $opens = @()
  for ($r = 0; $r -lt $Rounds; $r++) {
    "$c shown before: $([W]::Shown($w))"; Mark $c open; $opens += [math]::Round([W]::Open($recv, $w), 1); Start-Sleep -Milliseconds 700
    if ($r -eq 0) { Mark $c x; "$c front=$([W]::GetForegroundWindow() -eq $w)" }
    Mark $c type; Letters $w 'settings' 130; Start-Sleep -Milliseconds 500
    Mark $c down; Key $w 0x28 25 70; Start-Sleep -Milliseconds 300
    if ($r -eq 0) { Mark $c x; [W]::Save($w, "$dir\$c.png") }
    Mark $c erase; Key $w 8 8 130; Start-Sleep -Milliseconds 500
    Mark $c still; Start-Sleep -Milliseconds 700
    Mark $c close; Key $w 0x1B 1 600
    if ([W]::Shown($w)) { Key $w 0x1B 1 600 }
  }
  Mark $c x
  $p.Refresh(); "$c opens $($opens -join ' ') cpu $([int]($p.TotalProcessorTime.TotalMilliseconds - $cpu)) ms, memory $([int]($p.PrivateMemorySize64/1MB)) MB"
  Get-Process presentmon -ea 0 | Out-Null
  & "$env:TEMP\presentmon.exe" --terminate_existing_session *> $null
  Start-Sleep -Milliseconds 800
  if (-not $p.HasExited) { $p.Kill() }
}
$marks | Export-Csv "$dir\marks.csv" -NoTypeInformation
Stop-Transcript | Out-Null
Set-Content "$dir\done" ok
