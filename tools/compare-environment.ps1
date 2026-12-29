<#
.SYNOPSIS
Shows what a running program was given that Explorer does not have, or has otherwise: for a program that works from the Start
menu but not from Glint. Changes nothing. Of variables other than PATH only names are shown, as values can be secret.

.EXAMPLE
powershell -ExecutionPolicy Bypass -File compare-environment.ps1 "T3 Code*"
#>
param([string]$Program = 'T3 Code*')

Add-Type -TypeDefinition @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public static class GlintProcess {
    [DllImport("kernel32")] static extern IntPtr OpenProcess(int access, bool inherit, int id);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32")] static extern bool ReadProcessMemory(IntPtr process, IntPtr at, byte[] into, IntPtr size, out IntPtr read);
    [DllImport("ntdll")] static extern int NtQueryInformationProcess(IntPtr process, int what, byte[] into, int size, out int read);
    static byte[] Read(IntPtr process, long at, int size) {
        var bytes = new byte[size]; IntPtr read;
        if (!ReadProcessMemory(process, (IntPtr)at, bytes, (IntPtr)size, out read)) throw new Exception("cannot be read");
        return bytes;
    }
    // The folder it runs in first, then its variables.
    public static string[] Get(int id) {
        IntPtr process = OpenProcess(0x410, false, id);
        if (process == IntPtr.Zero) throw new Exception("cannot be opened (does it run as administrator?)");
        try {
            var basic = new byte[48]; int read;
            NtQueryInformationProcess(process, 0, basic, 48, out read);
            var parameters = Read(process, BitConverter.ToInt64(Read(process, BitConverter.ToInt64(basic, 8) + 0x20, 8), 0), 0x400);
            var all = new List<string> { Encoding.Unicode.GetString(Read(process, BitConverter.ToInt64(parameters, 0x40), BitConverter.ToUInt16(parameters, 0x38))) };
            string block = Encoding.Unicode.GetString(Read(process, BitConverter.ToInt64(parameters, 0x80), (int)BitConverter.ToInt64(parameters, 0x3F0)));
            foreach (string line in block.Split('\0')) { if (line.Length == 0) break; all.Add(line); }
            return all.ToArray();
        } finally { CloseHandle(process); }
    }
}
'@

function Get-Given([int]$Id) {
    $lines = [GlintProcess]::Get($Id)
    $variables = @{}
    foreach ($line in $lines | Select-Object -Skip 1) {
        $at = $line.IndexOf('=', 1)
        if ($at -gt 0 -and $line[0] -ne '=') { $variables[$line.Substring(0, $at)] = $line.Substring($at + 1) }
    }
    return @{ Folder = $lines[0]; Variables = $variables }
}

$explorer = Get-Given (Get-Process explorer | Sort-Object StartTime | Select-Object -First 1).Id
foreach ($name in 'glint', $Program) {
    # The first one is what was opened; the others are its own.
    $process = Get-Process -Name $name -ErrorAction SilentlyContinue | Sort-Object StartTime | Select-Object -First 1
    if (-not $process) { "== $name does not run"; continue }
    $parent = Get-Process -Id (Get-CimInstance Win32_Process -Filter "ProcessId=$($process.Id)").ParentProcessId -ErrorAction SilentlyContinue
    "== $($process.Name) $($process.MainModule.FileVersionInfo.FileVersion), opened by $(if ($parent) { $parent.Name } else { 'a program that has ended' })"
    $process.Path
    try { $given = Get-Given $process.Id } catch { "$($_.Exception.Message)"; continue }
    "Runs in: $($given.Folder)"
    $mine = $given.Variables; $theirs = $explorer.Variables
    "Only here: $(($mine.Keys | Where-Object { -not $theirs.ContainsKey($_) } | Sort-Object) -join ', ')"
    "Only Explorer: $(($theirs.Keys | Where-Object { -not $mine.ContainsKey($_) } | Sort-Object) -join ', ')"
    "Different: $(($mine.Keys | Where-Object { $theirs.ContainsKey($_) -and $theirs[$_] -cne $mine[$_] } | Sort-Object) -join ', ')"
    "Not filled in: $(($mine.Keys | Where-Object { $mine[$_] -match '%[^%;]+%' } | Sort-Object) -join ', ')"
    $here = @($mine['Path'] -split ';' | Where-Object { $_ }); $there = @($theirs['Path'] -split ';' | Where-Object { $_ })
    'PATH only here:'; $here | Where-Object { $_ -notin $there } | ForEach-Object { "  $_" }
    'PATH only Explorer:'; $there | Where-Object { $_ -notin $here } | ForEach-Object { "  $_" }
}
