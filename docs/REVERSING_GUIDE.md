# Finding the addresses for widescreen, 60 FPS and mouse aim

The launcher options need a few addresses inside `SLUS_210.40`. None of them
are published for this game, so they have to be found once. The quickest loop
is to test in **PCSX2** first (seconds per try with a `.pnach` cheat file), then
move what works into this project.

Tools: PCSX2 2.x (its debugger has a memory search and breakpoints), Ghidra
with the project from README step 3, and `work\scan\*` from `shield_scan`.

## 1. Widescreen

The 3D view is built from a projection that uses the screen's aspect ratio,
usually 4/3 (`0x3FAAAAAB`) or its inverse 0.75 (`0x3F400000`). Making the game
use 16/9 widens the view instead of stretching it.

1. Open `work\scan\summary.txt`. Every 4:3-looking constant is listed, in data
   and in code.
2. Test candidates in PCSX2 with a cheat file named after the game's CRC
   (PCSX2 shows it in the game properties), one line at a time:
   ```
   patch=1,EE,<address without 0x>,word,<replacement>
   ```
   The replacement values are in `work\scan\widescreen_candidates.ini` / `.toml`.
   For code candidates with two instructions, add both lines.
3. The right one widens the scene with no squashing. The HUD may stretch; that
   is normal and can be fixed later.
4. Move it into this project:
   - a **data** address goes in `dist\runtime_patches.ini` (and
     `config\runtime_patches.ini`) as
     `widescreen <address> <original> <replacement>`. No rebuild needed.
   - a **code** address goes in `config\shield_patches.toml` and needs
     `scripts\recompile.ps1`. These are always on; to make them follow the
     launcher toggle, move the logic into `src\game\shield_overrides.cpp`.

If no candidate works, the game may compute the aspect ratio at run time.
In PCSX2's debugger, search memory for the float 1.3333334 while in gameplay,
then set a write breakpoint on each hit to find the code that produces it.

## 2. 60 FPS

PS2 games at 30 FPS wait for two vertical blanks per frame. Two things usually
need changing:

1. **The frame limiter.** Look for a small integer (usually 2) that the main
   loop passes to, or compares with, a vblank counter. In PCSX2: memory-search
   for 2 during gameplay, narrow down while switching between gameplay and
   menus (menus sometimes run at 60), then poke candidates to 1 and watch the
   frame rate. In Ghidra, the main loop usually calls the SDK's `sceGsSyncV`
   (named for you if ghidra-ps2sdk is installed).
2. **Game speed.** If everything now runs twice as fast, the game steps its
   logic by a fixed amount per frame. Look for 1/30 as a float
   (`0x3D088889`, 0.0333) or the integer 30 near the physics and animation
   code, and halve it (`0x3C888889` for 1/60).

Data patches go in `runtime_patches.ini` under the `fps60` group. If the
limiter is an immediate in code, use `config\shield_patches.toml`.

## 3. Direct mouse aim (optional)

Mouse look already works by driving the right stick. For 1:1 aiming, write the
camera angles directly:

1. In PCSX2, memory-search for a float that changes as you turn the camera
   left and right (yaw, often radians), and one for up/down (pitch).
2. Set a write breakpoint on the yaw address. The function that writes it is
   the camera update; note its start address in Ghidra.
3. Fill in `kCameraUpdateFn`, `kCameraYawAddr` and `kCameraPitchAddr` in
   `src\game\shield_overrides.cpp`, check `kRadiansPerPixel` and the sign of
   yaw, then run `scripts\recompile.ps1 -SkipRecompile`.

When the hook is active, the stick-based mouse look turns itself off.

## 4. Lock the fixes to your exact build

Once things work, put the CRC32 that `shield_scan` (or the launcher's
Game files page) shows into the last argument of `PS2_REGISTER_GAME_OVERRIDE`
in `src\game\shield_overrides.cpp`, so the fixes never apply to a different
version of the executable.
