<#
.SYNOPSIS
launcher: build and test with little output.

.EXAMPLE
./dev.ps1                          # build everything (release)
./dev.ps1 test                     # build, then run the tests
./dev.ps1 rebuild                  # build from nothing
./dev.ps1 launch                   # build, then start it
./dev.ps1 stop                     # end the one started from here
#>
param(
    [ValidateSet('build', 'rebuild', 'test', 'launch', 'stop')]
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

# Windows cannot replace a program that runs.
$program = Join-Path $output 'launcher.exe'
$running = @(Get-Process launcher -ErrorAction SilentlyContinue | Where-Object Path -EQ $program)
if ($running) {
    $running | Stop-Process -Force
    $running | Wait-Process -Timeout 10
}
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
    if ($Task -eq 'launch' -or $running) { Start-Process -FilePath $program }
} finally {
    Pop-Location
}
