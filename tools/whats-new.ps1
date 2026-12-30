<#
.SYNOPSIS
Gives the part of docs/whats-new.md about one version, for its release. Fails when nobody has written it.

.EXAMPLE
./tools/whats-new.ps1 1.1.0
#>
param([Parameter(Mandatory)][string]$Version)

$ErrorActionPreference = 'Stop'
$all = (Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot '../docs/whats-new.md')) -replace "`r", ''
$part = [regex]::Match($all, "(?ms)^## $([regex]::Escape($Version))\n(.*?)(?=^## |\z)").Groups[1].Value.Trim()
if ($part -notmatch '(?m)^- \S') { throw "docs/whats-new.md says nothing about $Version. Write what is new and fixed (AGENTS.md, Releases)." }
# GitHub shows a line's end as one; here lines are only as long as the file's.
$part -replace '\n[ ]{2}(?=\S)', ' '
