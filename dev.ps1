<#
.SYNOPSIS
Glint: build and test with little output.

.EXAMPLE
./dev.ps1                          # build everything (release)
./dev.ps1 test                     # build, then run the tests
./dev.ps1 rebuild                  # build from nothing
./dev.ps1 launch                   # build, then start it
./dev.ps1 install                  # build, copy it to its own place and start it there
./dev.ps1 stop                     # end the one started from here
#>
param(
    [ValidateSet('build', 'rebuild', 'test', 'launch', 'install', 'stop')]
    [string]$Task = 'build'
)

$ErrorActionPreference = 'Stop'
$output = Join-Path $PSScriptRoot 'build/release'
$work = Join-Path $output '.work'

function Invoke-Step([string]$Label, [string]$Program, [string[]]$Arguments) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $lines = & $Program @Arguments 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE) {
        $lines | Write-Host
        Write-Host "$Label failed." -ForegroundColor Red
        exit 1
    }
    $lines | Select-String 'warning:' | ForEach-Object { Write-Host $_.Line -ForegroundColor Yellow }
    Write-Host ('{0} succeeded in {1:n1} s.' -f $Label, $watch.Elapsed.TotalSeconds)
}

# AUI's last commit, never its working tree, which its sessions edit while this builds. Checked out through an index of our
# own, so only files that changed between commits are written and built again.
function Sync-Aui {
    $source = 'C:\custom\code\AppleUIKit'
    $snapshot = Join-Path $PSScriptRoot 'build/aui-head'
    $stamp = "$snapshot.rev"
    $head = & git -C $source rev-parse HEAD
    if ($LASTEXITCODE) { throw "AppleUIKit was not found at $source" }
    if ((Test-Path -LiteralPath $stamp) -and (Get-Content -LiteralPath $stamp -Raw) -eq $head) { return }
    New-Item -ItemType Directory -Force -Path $snapshot | Out-Null
    $env:GIT_INDEX_FILE = "$snapshot.index"
    try { & git -C $source "--work-tree=$snapshot" read-tree --reset -u HEAD } finally { $env:GIT_INDEX_FILE = $null }
    if ($LASTEXITCODE) { throw "Could not check out AppleUIKit $head" }
    Set-Content -LiteralPath $stamp -Value $head -NoNewline
    Write-Host "AppleUIKit $($head.Substring(0, 7))."
}

# Windows cannot replace a program that runs, and only one launcher runs at a time.
$program = Join-Path $output 'glint.exe'
$place = Join-Path $env:LOCALAPPDATA 'Programs/glint'
$installed = Join-Path $place 'glint.exe'
function Stop-Launcher([string]$Path) {
    $found = @(Get-Process glint -ErrorAction SilentlyContinue | Where-Object Path -EQ ([IO.Path]::GetFullPath($Path)))
    if ($found) {
        $found | Stop-Process -Force
        $found | Wait-Process -Timeout 10
    }
    return $found.Count -gt 0
}
$running = Stop-Launcher $program
if ($Task -eq 'stop') { return }

Push-Location $PSScriptRoot
try {
    if ($Task -eq 'rebuild' -and (Test-Path -LiteralPath $output)) {
        Remove-Item -LiteralPath $output -Recurse -Force
    }
    Sync-Aui
    if (-not (Test-Path -LiteralPath (Join-Path $work 'build.ninja'))) {
        Invoke-Step 'Configure' 'cmake' @('--preset', 'release')
    }
    Invoke-Step 'Build' 'cmake' @('--build', '--preset', 'release', '--', '-k', '0')
    if ($Task -eq 'test') {
        Invoke-Step 'Tests' 'ctest' @('--test-dir', $work, '--output-on-failure', '--parallel', '6')
    }
    if ($Task -eq 'install') {
        # So building does not stop the one in daily use.
        [void](Stop-Launcher $installed)
        New-Item -ItemType Directory -Force -Path $place | Out-Null
        # Its file is still held for a moment after it has ended.
        for ($try = 1; ; ++$try) {
            try { Copy-Item -LiteralPath $program -Destination $place -Force; break }
            catch { if ($try -eq 20) { throw }; Start-Sleep -Milliseconds 100 }
        }
        # Anew, so what no longer comes with it goes. The owner's own are in the data folder.
        $extensions = Join-Path $place 'extensions'
        if (Test-Path -LiteralPath $extensions) { Remove-Item -LiteralPath $extensions -Recurse -Force }
        Copy-Item -LiteralPath (Join-Path $output 'extensions') -Destination $extensions -Recurse
        Start-Process -FilePath $installed
        Write-Host "Installed in $place."
    } elseif ($Task -eq 'launch' -or $running) {
        if ($Task -eq 'launch') { [void](Stop-Launcher $installed) }
        Start-Process -FilePath $program
    }
} finally {
    # Also after a failed build or test.
    if ($running -and -not (Get-Process glint -ErrorAction SilentlyContinue) -and (Test-Path -LiteralPath $program)) {
        Start-Process -FilePath $program
    }
    Pop-Location
}
