<#
.SYNOPSIS
  One-time setup: fetches PS2Recomp at the tested version, applies this
  project's patches to it, and builds the tools and the launcher.

  Run it from "Developer PowerShell for VS 2022" so the compiler is on PATH.
#>
param(
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Ext = Join-Path $Root 'external\PS2Recomp'
$PinnedCommit = 'ccc1655f4fe015b1615eb1a5d63e15acf6d69561'  # ran-j/PS2Recomp, 2026-11-24

function Require-Command([string]$Name, [string]$Hint) {
    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) { throw "$Name was not found. $Hint" }
}

# Runs a native program and stops on failure. Avoids PowerShell 5.1 turning
# stderr output into terminating errors.
function Invoke-Native([string]$Exe, [string[]]$Arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $Exe @Arguments | Out-Host; $code = $LASTEXITCODE } finally { $ErrorActionPreference = $old }
    if ($code -ne 0) { throw "$Exe $($Arguments -join ' ') failed (exit $code)" }
}

function Test-Native([string]$Exe, [string[]]$Arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $Exe @Arguments 2>&1 | Out-Null; return ($LASTEXITCODE -eq 0) } finally { $ErrorActionPreference = $old }
}

Require-Command git 'Install Git for Windows: https://git-scm.com/download/win'
Require-Command cmake 'Install CMake 3.21+, or run this from "Developer PowerShell for VS 2022", which includes it.'

# ---- PS2Recomp ---------------------------------------------------------------
if (-not (Test-Path (Join-Path $Ext '.git'))) {
    Write-Host 'Cloning ran-j/PS2Recomp ...'
    New-Item -ItemType Directory -Force -Path (Split-Path $Ext) | Out-Null
    Invoke-Native git @('clone', 'https://github.com/ran-j/PS2Recomp.git', $Ext)
}

Push-Location $Ext
try {
    $head = (& git rev-parse HEAD).Trim()
    if ($head -ne $PinnedCommit) {
        if (& git status --porcelain) {
            throw ("external\PS2Recomp is at a different commit and has changes. " +
                   "Delete the external\PS2Recomp folder and rerun this script to reset it.")
        }
        Invoke-Native git @('fetch', 'origin')
        Invoke-Native git @('checkout', '--quiet', $PinnedCommit)
    }
    if (Test-Path '.gitmodules') { Invoke-Native git @('submodule', 'update', '--init', '--recursive') }

    foreach ($patch in Get-ChildItem (Join-Path $Root 'patches\ps2recomp\*.patch') | Sort-Object Name) {
        if (Test-Native git @('apply', '--check', $patch.FullName)) {
            Invoke-Native git @('apply', $patch.FullName)
            Write-Host "Applied $($patch.Name)"
        } elseif (Test-Native git @('apply', '--reverse', '--check', $patch.FullName)) {
            Write-Host "Already applied: $($patch.Name)"
        } else {
            throw "$($patch.Name) does not apply to external\PS2Recomp. Reset it with 'git -C external\PS2Recomp checkout .' and rerun."
        }
    }
} finally {
    Pop-Location
}

if ($SkipBuild) { Write-Host 'Setup done (build skipped).'; return }

# ---- Build PS2Recomp's recompiler + this project's tools and launcher -------
$ps2Build = Join-Path $Ext 'out\build'
Write-Host 'Configuring PS2Recomp (first run downloads raylib, imgui and ffmpeg; be patient) ...'
Invoke-Native cmake @('-S', $Ext, '-B', $ps2Build,
    '-DPS2X_BUILD_TEST=OFF', '-DPS2X_BUILD_STUDIO=OFF',
    '-DPS2X_ENABLE_AGRESSIVE_LOGS=OFF')
Invoke-Native cmake @('--build', $ps2Build, '--config', 'Release', '--target', 'ps2_recomp', 'ps2_analyzer', '--parallel')

$ourBuild = Join-Path $Root 'build'
Invoke-Native cmake @('-S', $Root, '-B', $ourBuild)
Invoke-Native cmake @('--build', $ourBuild, '--config', 'Release', '--parallel')

Write-Host ''
Write-Host 'Setup done. Next:'
Write-Host '  1. .\scripts\extract_iso.ps1 -IsoPath "<your The Shield .iso>"'
Write-Host '  2. Map functions in Ghidra (see README, step 3)'
Write-Host '  3. .\scripts\recompile.ps1'
