<#
.SYNOPSIS
  Recompiles SLUS_210.40 to C++, builds the game exe with this project's fixes,
  and puts everything the launcher needs in dist\.

.PARAMETER UseAnalyzer
  Use PS2Recomp's built-in analyzer instead of a Ghidra export. Quicker to try,
  but finds fewer functions on a stripped retail game like this one.

.PARAMETER SkipRecompile
  Only rebuild the exe (after editing src\game\*.cpp), keeping the generated C++.
#>
param(
    [switch]$UseAnalyzer,
    [switch]$SkipRecompile,
    [switch]$NoConsole
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Ext = Join-Path $Root 'external\PS2Recomp'
$Work = Join-Path $Root 'work'
$Generated = Join-Path $Work 'generated'
$Elf = Join-Path $Root 'game\SLUS_210.40'
$Dist = Join-Path $Root 'dist'
$Ps2Build = Join-Path $Ext 'out\build'
$Runner = Join-Path $Ext 'ps2xRuntime\src\runner'
$RuntimeInclude = Join-Path $Ext 'ps2xRuntime\include'

function Invoke-Native([string]$Exe, [string[]]$Arguments) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $Exe @Arguments | Out-Host; $code = $LASTEXITCODE } finally { $ErrorActionPreference = $old }
    if ($code -ne 0) { throw "$Exe $($Arguments -join ' ') failed (exit $code)" }
}

function Find-Exe([string]$Dir, [string]$Name) {
    $hit = Get-ChildItem -Path $Dir -Recurse -Filter $Name -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $hit) { throw "$Name not found under $Dir. Run scripts\setup.ps1 first." }
    return $hit.FullName
}

function To-TomlPath([string]$Path) { return ($Path -replace '\\', '/') }

# Replaces the first "key = ..." line (or adds it under [general]) with a string value.
function Set-TomlLine([string]$Text, [string]$Key, [string]$Value) {
    $line = "$Key = `"$Value`""
    $re = New-Object System.Text.RegularExpressions.Regex ("(?m)^[ \t]*" + [regex]::Escape($Key) + "[ \t]*=.*$")
    if ($re.IsMatch($Text)) {
        $evaluator = [System.Text.RegularExpressions.MatchEvaluator] { param($m) $line }.GetNewClosure()
        return $re.Replace($Text, $evaluator, 1)
    }
    $general = New-Object System.Text.RegularExpressions.Regex '(?m)^\[general\][ \t]*\r?$'
    $evaluator = [System.Text.RegularExpressions.MatchEvaluator] { param($m) $m.Value + "`n" + $line }.GetNewClosure()
    return $general.Replace($Text, $evaluator, 1)
}

if (-not (Test-Path -LiteralPath $Elf)) { throw "Missing $Elf. Run scripts\extract_iso.ps1 first." }
New-Item -ItemType Directory -Force -Path $Work | Out-Null

if (-not $SkipRecompile) {
    # ---- 1. Base config: Ghidra export (preferred) or the analyzer --------------
    $ghidraToml = Join-Path $Work 'ghidra\shield_ghidra.toml'
    $baseToml = $null
    if (-not $UseAnalyzer -and (Test-Path -LiteralPath $ghidraToml)) {
        $baseToml = $ghidraToml
        Write-Host "Using Ghidra export: $ghidraToml"
    } else {
        if (-not $UseAnalyzer) {
            Write-Warning "No Ghidra export at $ghidraToml; falling back to ps2_analyzer (see README step 3 for the better route)."
        }
        $analyzer = Find-Exe $Ps2Build 'ps2_analyzer.exe'
        $baseToml = Join-Path $Work 'analyzer.toml'
        Invoke-Native $analyzer @($Elf, $baseToml)
    }

    # ---- 2. Merge: base config + our paths + our instruction patches -----------
    $text = Get-Content -LiteralPath $baseToml -Raw
    $text = Set-TomlLine $text 'input' (To-TomlPath $Elf)
    $text = Set-TomlLine $text 'output' (To-TomlPath $Generated)
    if ($text -match '(?m)^\[patches\]') {
        Write-Warning 'The base config already has a [patches] table; config\shield_patches.toml was not appended.'
    } else {
        $text += "`r`n`r`n# ---- appended from config\shield_patches.toml ----`r`n"
        $text += Get-Content -LiteralPath (Join-Path $Root 'config\shield_patches.toml') -Raw
    }
    $merged = Join-Path $Work 'shield_recomp.toml'
    [System.IO.File]::WriteAllText($merged, $text)

    # ---- 3. Recompile -----------------------------------------------------------
    if (Test-Path -LiteralPath $Generated) { Remove-Item -LiteralPath $Generated -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Generated | Out-Null
    $recomp = Find-Exe $Ps2Build 'ps2_recomp.exe'
    Write-Host 'Recompiling MIPS -> C++ ...'
    Invoke-Native $recomp @($merged)
}

# ---- 4. Hand the generated code and our fixes to the runtime ------------------
if (-not (Get-ChildItem -LiteralPath $Generated -Filter '*.cpp' -ErrorAction SilentlyContinue)) {
    throw "No generated C++ in $Generated. Run without -SkipRecompile."
}
Get-ChildItem -LiteralPath $Runner -Filter '*.cpp' | Remove-Item -Force
Copy-Item -Path (Join-Path $Generated '*.cpp') -Destination $Runner
Copy-Item -Path (Join-Path $Generated '*.h') -Destination $RuntimeInclude -Force
Copy-Item -Path (Join-Path $Root 'src\game\*.cpp') -Destination $Runner

# ---- 5. Build the game exe ----------------------------------------------------
$consoleFlag = if ($NoConsole) { 'OFF' } else { 'ON' }
Invoke-Native cmake @('-S', $Ext, '-B', $Ps2Build,
    '-DPS2X_BUILD_TEST=OFF', '-DPS2X_BUILD_STUDIO=OFF',
    '-DPS2X_ENABLE_AGRESSIVE_LOGS=OFF', "-DPS2X_SHOW_WINDOWS_CONSOLE=$consoleFlag")
Write-Host 'Building the game exe (thousands of files; the first build takes a long time) ...'
Invoke-Native cmake @('--build', $Ps2Build, '--config', 'Release', '--target', 'ps2EntryRunner', '--parallel')

# ---- 6. dist\ -----------------------------------------------------------------
$runnerExe = Find-Exe $Ps2Build 'ps2EntryRunner.exe'
New-Item -ItemType Directory -Force -Path $Dist | Out-Null
Copy-Item -LiteralPath $runnerExe -Destination (Join-Path $Dist 'ShieldRecomp.exe') -Force
Get-ChildItem -LiteralPath (Split-Path $runnerExe) -Filter '*.dll' | Copy-Item -Destination $Dist -Force

$launcher = Get-ChildItem -Path (Join-Path $Root 'build') -Recurse -Filter 'ShieldLauncher.exe' -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($launcher) { Copy-Item -LiteralPath $launcher.FullName -Destination $Dist -Force }
else { Write-Warning 'ShieldLauncher.exe not built yet (scripts\setup.ps1 builds it).' }

$patchFile = Join-Path $Dist 'runtime_patches.ini'
if (-not (Test-Path -LiteralPath $patchFile)) {
    Copy-Item -LiteralPath (Join-Path $Root 'config\runtime_patches.ini') -Destination $patchFile
}

Write-Host ''
Write-Host "Built: $Dist\ShieldRecomp.exe"
Write-Host "Start it with $Dist\ShieldLauncher.exe"
