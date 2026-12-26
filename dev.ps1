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
    if (-not (Test-Path -LiteralPath (Join-Path $work 'build.ninja'))) {
        Invoke-Step 'Configure' 'cmake' @('--preset', 'release')
    }
    Invoke-Step 'Build' 'cmake' @('--build', '--preset', 'release')
    if ($Task -eq 'test') {
        Invoke-Step 'Tests' 'ctest' @('--test-dir', $work, '--output-on-failure', '--parallel', '6')
    }
    if ($Task -eq 'launch' -or $running) { Start-Process -FilePath $program }
} finally {
    Pop-Location
}
