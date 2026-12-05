<#
.SYNOPSIS
  Copies the game files out of your own The Shield (USA) disc image and writes
  a short summary you can paste into the chat.

.EXAMPLE
  .\scripts\extract_iso.ps1 -IsoPath "D:\Games\Shield, The - The Game (USA).iso"

.EXAMPLE
  # If mounting from the script fails, mount the ISO yourself (right-click > Mount)
  # and pass its drive letter instead:
  .\scripts\extract_iso.ps1 -Drive E
#>
param(
    [string]$IsoPath,
    [string]$Drive
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$GameDir = Join-Path $Root 'game'
$WorkDir = Join-Path $Root 'work'
$ExpectedElf = 'SLUS_210.40'

if (-not $IsoPath -and -not $Drive) {
    throw 'Pass -IsoPath <your .iso> or -Drive <letter of the mounted disc>.'
}

New-Item -ItemType Directory -Force -Path $GameDir, $WorkDir | Out-Null

$mounted = $false
$isoFull = $null
try {
    if ($IsoPath) {
        $isoFull = (Resolve-Path -LiteralPath $IsoPath).Path
        Write-Host "Mounting $isoFull ..."
        $image = Mount-DiskImage -ImagePath $isoFull -PassThru
        $mounted = $true
        $letter = $null
        for ($i = 0; $i -lt 20 -and -not $letter; $i++) {
            $letter = ($image | Get-Volume).DriveLetter
            if (-not $letter) { Start-Sleep -Milliseconds 500 }
        }
        if (-not $letter) { throw 'The ISO mounted but got no drive letter. Mount it yourself and use -Drive.' }
        $Drive = "$letter"
    }

    $src = ($Drive.TrimEnd(':', '\')) + ':\'
    if (-not (Test-Path -LiteralPath (Join-Path $src 'SYSTEM.CNF'))) {
        throw "No SYSTEM.CNF on $src. Is that the PS2 disc?"
    }

    # SYSTEM.CNF says which program the disc boots, e.g. BOOT2 = cdrom0:\SLUS_210.40;1
    $cnf = Get-Content -LiteralPath (Join-Path $src 'SYSTEM.CNF') -Raw
    $bootElf = $null
    if ($cnf -match 'BOOT2\s*=\s*cdrom0:\\([^;\r\n]+)') { $bootElf = $Matches[1].Trim() }
    if (-not $bootElf) { throw 'Could not read the BOOT2 line in SYSTEM.CNF.' }
    if ($bootElf -ne $ExpectedElf) {
        Write-Warning "This disc boots $bootElf, not $ExpectedElf (The Shield, USA). Continuing, but the game fixes target $ExpectedElf."
    }

    # The recompiled game reads its data from the folder its ELF is in, so copy the whole disc.
    Write-Host "Copying the disc to $GameDir (a few GB, this takes a while) ..."
    & robocopy $src $GameDir /E /R:1 /W:1 /NFL /NDL /NJH /NP | Out-Host
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed with code $LASTEXITCODE" }

    # Disc files are read-only after copying from an ISO; the game writes nothing
    # here, but clearing the flag keeps later rebuild steps simple.
    Get-ChildItem -LiteralPath $GameDir -Recurse -File | ForEach-Object { $_.IsReadOnly = $false }

    $files = Get-ChildItem -LiteralPath $GameDir -Recurse -File
    $listing = $files | ForEach-Object {
        '{0,12}  {1}' -f $_.Length, $_.FullName.Substring($GameDir.Length + 1)
    }
    $listing | Set-Content -LiteralPath (Join-Path $WorkDir 'disc_files.txt') -Encoding UTF8
}
finally {
    if ($mounted) { Dismount-DiskImage -ImagePath $isoFull | Out-Null }
}

$elfPath = Join-Path $GameDir $bootElf
$sha = (Get-FileHash -LiteralPath $elfPath -Algorithm SHA256).Hash

# ---- Summary for the chat ----------------------------------------------------
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add('=== The Shield disc summary ===')
$lines.Add("boot ELF: $bootElf")
$lines.Add("ELF sha256: $sha")
$lines.Add("disc files: $($files.Count), total $([math]::Round(($files | Measure-Object Length -Sum).Sum / 1MB)) MB")
$lines.Add('')
$lines.Add('SYSTEM.CNF:')
$cnf.Trim() -split "`r?`n" | ForEach-Object { $lines.Add("  $_") }
$lines.Add('')
$lines.Add('top-level folders and files:')
Get-ChildItem -LiteralPath $GameDir | Sort-Object Name | ForEach-Object {
    if ($_.PSIsContainer) {
        $n = (Get-ChildItem -LiteralPath $_.FullName -Recurse -File).Count
        $lines.Add("  [$($_.Name)]  $n files")
    } else {
        $lines.Add("  $($_.Name)  $($_.Length) bytes")
    }
}
$lines.Add('')
$lines.Add('file types:')
$files | Group-Object { $_.Extension.ToUpperInvariant() } | Sort-Object Count -Descending | ForEach-Object {
    $ext = if ($_.Name) { $_.Name } else { '(none)' }
    $lines.Add(('  {0,-8} {1,6} files' -f $ext, $_.Count))
}
$lines.Add('')
$lines.Add('code modules (IRX / ELF / ERX / overlays):')
$files | Where-Object { $_.Extension -match '^\.(IRX|ELF|ERX|REL|OVL|DLL)$' -or $_.Name -eq $bootElf } | ForEach-Object {
    $lines.Add(('  {0,10}  {1}' -f $_.Length, $_.FullName.Substring($GameDir.Length + 1)))
}

# Add the ELF analysis if the tools have been built (scripts\setup.ps1).
$scan = Get-ChildItem -Path (Join-Path $Root 'build') -Recurse -Filter 'shield_scan.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($scan) {
    $scanOut = & $scan.FullName $elfPath (Join-Path $WorkDir 'scan')
    $lines.Add('')
    $scanOut | ForEach-Object { $lines.Add($_) }
} else {
    $lines.Add('')
    $lines.Add('(ELF analysis skipped: run scripts\setup.ps1 first to build shield_scan)')
}

$summaryPath = Join-Path $WorkDir 'summary.txt'
$lines | Set-Content -LiteralPath $summaryPath -Encoding UTF8
try { $lines -join "`r`n" | Set-Clipboard } catch { }

Write-Host ''
Write-Host "Done. Game files are in: $GameDir"
Write-Host "Summary written to:      $summaryPath (also copied to your clipboard)"
Write-Host 'Paste the summary into the chat so the project can be tuned to your disc.'
