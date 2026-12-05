# The Shield – PC Recompilation

A native Windows port of **The Shield** (PS2, USA, SLUS-21040) built by static
recompilation with [PS2Recomp](https://github.com/ran-j/PS2Recomp), plus a
launcher that adds modern options: any resolution, borderless fullscreen,
widescreen, 60 FPS, mouse look and full keyboard/mouse rebinding.

**This repository contains no game code or data.** You supply your own disc
image; the scripts extract and recompile it on your machine. Never commit
`game/`, `work/` or `dist/` (they are in `.gitignore`).

## Status

This is the project skeleton plus the tooling. The game has not been booted
through the recompiler yet, so expect the first runs to stop on missing
functions or unimplemented hardware. Fixing those is the main work ahead.

| Feature | State |
|---|---|
| Resolution, windowed / borderless / fullscreen, VSync, 4:3 / 16:9 / stretch | Done in the runtime patch; works once the game boots |
| Keyboard + mouse rebinding, mouse look via right stick, gamepad | Done in the runtime patch |
| Direct mouse aim (writes camera angles) | Hook ready in `src/game/shield_overrides.cpp`; needs camera addresses |
| Widescreen (wider 3D view, not stretched) | Patch system ready; needs this game's aspect-ratio address (`shield_scan` lists candidates) |
| 60 FPS | Patch system ready; needs this game's frame-limiter address |
| Rendering 3D above 640x448 | Not yet: PS2Recomp's renderer is CPU-based; needs a GPU renderer |

## Requirements

- Windows 10/11, 64-bit
- Visual Studio 2022 with **Desktop development with C++** (includes CMake)
- Git for Windows
- Ghidra 12.1+ with these extensions:
  [ghidra-emotionengine-reloaded](https://github.com/chaoticgd/ghidra-emotionengine-reloaded)
  (PS2 CPU support) and, optionally, ghidra-ps2sdk (names Sony library
  functions; it is a separate extension that builds on the one above)
- About 15 GB of free disk space
- Your own The Shield (USA) disc image (`.iso`)

## Steps

Run everything from **Developer PowerShell for VS 2022**, in this folder. If
Windows refuses to run the scripts, first run
`Set-ExecutionPolicy -Scope Process Bypass`.

**1. Set up** (once). Fetches PS2Recomp at the tested commit, applies
`patches/ps2recomp/*.patch`, and builds the recompiler, `shield_scan` and the launcher.

```powershell
.\scripts\setup.ps1
```

**2. Extract your disc.** Copies the disc into `game\` and writes
`work\summary.txt` (also copied to your clipboard). Paste the summary into
the chat to tune the project to your disc.

```powershell
.\scripts\extract_iso.ps1 -IsoPath "D:\Games\Shield, The - The Game (USA).iso"
```

**3. Map the functions in Ghidra.** The game's executable has no symbols, so
Ghidra finds the functions:

1. Install the extensions above (File > Install Extensions), restart Ghidra.
2. New project, then File > Import File > `game\SLUS_210.40`. Accept the
   detected format (it should say MIPS R5900 / Emotion Engine).
3. Open it, and run auto-analysis with the defaults (takes several minutes).
4. Window > Script Manager > Manage Script Directories, add
   `external\PS2Recomp\ps2xRecomp\tools\ghidra`, then run `ExportPS2Functions.java`.
   Save the TOML as `work\ghidra\shield_ghidra.toml` and the CSV as
   `work\ghidra\shield_ghidra.csv`.

To try things before setting up Ghidra, skip this step and run step 4 with
`-UseAnalyzer`. PS2Recomp's own analyzer is quicker but finds fewer functions
in a retail game like this one.

**4. Recompile and build.**

```powershell
.\scripts\recompile.ps1
```

This merges the Ghidra export with `config\shield_patches.toml`, converts the
game to C++ (`work\generated`), builds it together with `src\game\*.cpp`, and
puts `ShieldRecomp.exe`, `ShieldLauncher.exe` and `runtime_patches.ini` in `dist\`.
After editing only `src\game\*.cpp`, add `-SkipRecompile` to rebuild quickly.

**5. Play.** Run `dist\ShieldLauncher.exe`, check the settings, and press PLAY.
In game: **F10** frees or recaptures the mouse, **F11** toggles fullscreen.
Logs appear in the console window next to the game.

## How the pieces fit

```
your .iso ──extract_iso.ps1──► game\  (disc files; the game reads its data here)
                                  │
                  Ghidra export ──┤
                                  ▼
config\shield_patches.toml ──► recompile.ps1 ──► ShieldRecomp.exe ◄── ShieldLauncher.exe
src\game\shield_overrides.cpp ─┘                      ▲                 │ writes
                                                      │                 ▼
                                    runtime_patches.ini, ps2x_settings.ini
```

| Path | What it is |
|---|---|
| `scripts/` | setup, disc extraction, recompile and build |
| `patches/ps2recomp/` | changes to PS2Recomp: settings file, window modes, aspect ratio, mouse look, bindings, F10/F11 |
| `src/game/shield_overrides.cpp` | game-specific fixes, compiled into the game: patch loader and mouse-aim hook |
| `config/shield_patches.toml` | instruction patches applied while recompiling (values built into code) |
| `config/runtime_patches.ini` | memory patches applied at start-up, by group: `always`, `widescreen`, `fps60` |
| `tools/shield_scan/` | prints an ELF summary and finds widescreen candidates |
| `launcher/` | the launcher (raylib + Dear ImGui) |
| `docs/REVERSING_GUIDE.md` | how to find the widescreen, 60 FPS and camera addresses |

### Two kinds of patches

Because the game is translated to C++ ahead of time, a constant written
directly into an instruction (a `lui`/`ori` pair) is part of the compiled exe
and cannot be changed in memory. Such patches go in `config/shield_patches.toml`
and need a recompile. Constants stored as data can be patched at start-up from
`runtime_patches.ini`, and switched on or off from the launcher. `shield_scan`
reports which kind each candidate is.

## Updating PS2Recomp

`scripts/setup.ps1` pins PS2Recomp to a tested commit. To move to a newer one,
update `$PinnedCommit`, delete `external\PS2Recomp`, run setup, fix any patch
conflicts, and regenerate the patch with
`git -C external\PS2Recomp diff > patches\ps2recomp\0001-host-settings-mouse-aspect.patch`
(after `git add -N ps2xRuntime/include/ps2_host_settings.h`).

## License

Scripts and source in this repository: your choice. PS2Recomp is GPL-3.0, so a
distributed build of the game exe falls under the GPL. raylib (zlib) and
Dear ImGui (MIT) are used by the launcher.
