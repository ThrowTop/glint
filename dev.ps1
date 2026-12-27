<#
.SYNOPSIS
Glint: build and test with little output.

.EXAMPLE
./dev.ps1                          # build everything (release)
./dev.ps1 test                     # build, then run the tests
./dev.ps1 rebuild                  # build from nothing
./dev.ps1 launch                   # build, then start it
./dev.ps1 configure                # only CMake, with -CMakeArgument (the release workflow)
./dev.ps1 package                  # build, test and make the installer in build/dist
./dev.ps1 install                  # build, make the installer and run it silently
./dev.ps1 stop                     # end the one started from here
#>
param(
    [ValidateSet('build', 'rebuild', 'test', 'launch', 'configure', 'package', 'install', 'stop')]
    [string]$Task = 'build',
    [string[]]$CMakeArgument = @()
)

$ErrorActionPreference = 'Stop'
$output = Join-Path $PSScriptRoot 'build/release'
$work = Join-Path $output '.work'

function Invoke-Step([string]$Label, [string]$Program, [string[]]$Arguments) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $lines = & $Program @Arguments 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE) {
        # GitHub's log is public and AppleUIKit's source is not: without the lines of code that the compiler shows.
        if ($env:CI) { $lines | Select-String 'error|fail' | Select-Object -First 30 | ForEach-Object { Write-Host $_.Line } }
        else { $lines | Write-Host }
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
    # The release is built with the same one.
    Set-Content -LiteralPath (Join-Path $PSScriptRoot 'aui.rev') -Value $head
    Write-Host "AppleUIKit $($head.Substring(0, 7))."
}

# Puts together what is installed and packs it. Returns the installer.
function New-Installer {
    $compiler = @((Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source, "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 7\ISCC.exe") | Where-Object { $_ -like '*Inno Setup 7*' -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
    if (-not $compiler) { throw 'Inno Setup 7 was not found: winget install --id JRSoftware.InnoSetup.7 -e' }
    $version = [regex]::Match((Get-Content -Raw (Join-Path $PSScriptRoot 'CMakeLists.txt')), 'project\(launcher VERSION (\d+\.\d+\.\d+)').Groups[1].Value
    $stage = Join-Path $PSScriptRoot 'build/stage'
    $dist = Join-Path $PSScriptRoot 'build/dist'
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $stage, $dist | Out-Null
    Copy-Item -LiteralPath $program, (Join-Path $PSScriptRoot 'LICENSE.md') -Destination $stage
    # From the source: the build's folder keeps files that are gone here.
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'extensions') -Destination $stage -Recurse
    $licenses = [ordered]@{ 'LuaJIT' = Join-Path $work '_deps/luajit-src/COPYRIGHT'
        'FreeType (portions of this software are copyright The FreeType Project, www.freetype.org)' =
            Join-Path $PSScriptRoot 'build/aui-head/third_party/freetype/FTL.TXT'
        'Open English WordNet and Google Books Ngram' = Join-Path $PSScriptRoot 'extensions/define/LICENSE.txt' }
    $licenses.GetEnumerator() | ForEach-Object { "$($_.Key)`n`n$(Get-Content -Raw -LiteralPath $_.Value)`n" } |
        Set-Content -LiteralPath (Join-Path $stage 'licenses.txt')
    Invoke-Step 'Installer' $compiler @('/Q', "/DAppVersion=$version", "/DSourceDir=$stage", "/DOutputDir=$dist",
        (Join-Path $PSScriptRoot 'installer/glint.iss')) | Out-Host
    return Join-Path $dist "Glint-$version-Setup.exe"
}

# Windows cannot replace a program that runs, and only one launcher runs at a time.
$program = Join-Path $output 'glint.exe'
$installed = Join-Path $env:LOCALAPPDATA 'Programs/Glint/glint.exe'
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
    if ($Task -eq 'configure' -or -not (Test-Path -LiteralPath (Join-Path $work 'build.ninja'))) {
        Invoke-Step 'Configure' 'cmake' (@('--preset', 'release') + $CMakeArgument)
    }
    if ($Task -eq 'configure') { return }
    Invoke-Step 'Build' 'cmake' @('--build', '--preset', 'release', '--', '-k', '0')
    if ($Task -in 'test', 'package') {
        Invoke-Step 'Tests' 'ctest' @('--test-dir', $work, '--output-on-failure', '--parallel', '6')
    }
    if ($Task -in 'package', 'install') {
        $setup = New-Installer
    }
    if ($Task -eq 'install') {
        $run = Start-Process -FilePath $setup -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru
        if ($run.ExitCode) { throw "The installer failed ($($run.ExitCode))." }
        Write-Host "Installed in $(Split-Path $installed)."    } elseif ($Task -eq 'launch' -or $running) {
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
