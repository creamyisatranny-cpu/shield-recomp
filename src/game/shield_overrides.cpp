// Game-specific fixes for The Shield (USA, SLUS-21040).
//
// recompile.ps1 copies this file into PS2Recomp's runner folder, so it is built
// into the game exe. It runs once, right after the ELF is loaded and before the
// game's first instruction.
//
// What it does today:
//   1. Applies runtime_patches.ini: memory patches grouped as "always",
//      "widescreen" and "fps60". A group is applied only when the launcher has
//      that option on, and each patch only when memory holds the expected
//      original value, so a wrong address cannot corrupt anything silently.
//   2. Provides hook points for mouse aiming that writes the camera directly.
//      They stay off until the camera addresses are found (docs/REVERSING_GUIDE.md).
//
// Patches to values that are built into code (lui/ori immediates) do NOT work
// here: that code is already C++. Those go in config/shield_patches.toml.

#include "game_overrides.h"
#include "ps2_host_settings.h"
#include "ps2_runtime.h"
#include "runtime/ps2_memory.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

// Named (not anonymous) because PS2Recomp unity-builds this folder: several
// .cpp files share one translation unit, so helper names must not collide.
namespace shield_game
{
    // ---------------------------------------------------------------------
    // Direct mouse-aim hook (optional). Fill these in once they are known.
    //   kCameraUpdateFn  start of the function that updates the player camera
    //   kCameraYawAddr   float, horizontal camera angle (radians)
    //   kCameraPitchAddr float, vertical camera angle (radians)
    // While any of them is 0 the hook is not installed, and mouse look goes
    // through the right stick instead (see ps2_pad.cpp).
    // ---------------------------------------------------------------------
    constexpr uint32_t kCameraUpdateFn = 0x00000000u;
    constexpr uint32_t kCameraYawAddr = 0x00000000u;
    constexpr uint32_t kCameraPitchAddr = 0x00000000u;
    constexpr float kRadiansPerPixel = 0.0022f;
    constexpr float kPitchLimit = 1.2f;

    PS2Runtime::RecompiledFunction g_originalCameraUpdate = nullptr;

    float readFloat(PS2Memory &mem, uint32_t addr)
    {
        const uint32_t bits = mem.read32(addr);
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    void writeFloat(PS2Memory &mem, uint32_t addr, float f)
    {
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        mem.write32(addr, bits);
    }

    void cameraUpdateHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_originalCameraUpdate(rdram, ctx, runtime);

        static Vector2 prev = GetMousePosition();
        const Vector2 pos = GetMousePosition();
        const float dx = pos.x - prev.x;
        const float dy = pos.y - prev.y;
        prev = pos;
        if (!IsCursorHidden() || (dx == 0.0f && dy == 0.0f))
            return;

        const auto &s = ps2_host::settings();
        PS2Memory &mem = runtime->memory();
        const float yaw = readFloat(mem, kCameraYawAddr) - dx * kRadiansPerPixel * s.mouseSensitivity;
        float pitch = readFloat(mem, kCameraPitchAddr) + dy * kRadiansPerPixel * s.mouseSensitivity * (s.invertY ? -1.0f : 1.0f);
        pitch = std::clamp(pitch, -kPitchLimit, kPitchLimit);
        writeFloat(mem, kCameraYawAddr, yaw);
        writeFloat(mem, kCameraPitchAddr, pitch);
    }

    void installCameraHook(PS2Runtime &runtime)
    {
        if (kCameraUpdateFn == 0 || kCameraYawAddr == 0 || kCameraPitchAddr == 0)
            return;
        if (!ps2_host::settings().mouseLook)
            return;
        g_originalCameraUpdate = runtime.lookupFunction(kCameraUpdateFn);
        if (!g_originalCameraUpdate)
        {
            std::cerr << "[shield] camera hook: no recompiled function at 0x" << std::hex << kCameraUpdateFn
                      << std::dec << ", hook skipped\n";
            return;
        }
        runtime.registerFunction(kCameraUpdateFn, cameraUpdateHook);
        ps2_host::mouseAimHandledByGame().store(true);
        std::cout << "[shield] direct mouse aim hooked at 0x" << std::hex << kCameraUpdateFn << std::dec << "\n";
    }

    // ---------------------------------------------------------------------
    // runtime_patches.ini
    //   group  address  expected  replacement   ; comment
    // group: always | widescreen | fps60
    // ---------------------------------------------------------------------
    bool parseHex(const std::string &text, uint32_t &out)
    {
        try
        {
            size_t used = 0;
            const unsigned long v = std::stoul(text, &used, 0);
            if (used != text.size())
                return false;
            out = static_cast<uint32_t>(v);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    std::filesystem::path resolvePatchFile(const std::string &name)
    {
        std::filesystem::path p(name);
        if (p.is_absolute())
            return p;
        // Relative paths are relative to the settings file, which the launcher
        // keeps next to the game exe.
        const std::filesystem::path settingsDir = std::filesystem::path(ps2_host::settingsPath()).parent_path();
        return settingsDir.empty() ? p : settingsDir / p;
    }

    void applyPatchFile(PS2Runtime &runtime)
    {
        const auto &s = ps2_host::settings();
        const std::filesystem::path path = resolvePatchFile(s.patchFile);
        std::ifstream in(path);
        if (!in)
        {
            std::cout << "[shield] no patch file at " << path.string() << "\n";
            return;
        }

        PS2Memory &mem = runtime.memory();
        int applied = 0;
        int skipped = 0;
        int lineNo = 0;
        std::string line;
        while (std::getline(in, line))
        {
            ++lineNo;
            const size_t cut = line.find_first_of("#;");
            if (cut != std::string::npos)
                line.resize(cut);
            std::istringstream fields(line);
            std::string group, addrText, expectedText, replacementText;
            if (!(fields >> group >> addrText >> expectedText >> replacementText))
                continue;

            bool enabled = false;
            if (group == "always")
                enabled = true;
            else if (group == "widescreen")
                enabled = s.widescreenHack;
            else if (group == "fps60")
                enabled = s.fps60Hack;
            else
            {
                std::cerr << "[shield] " << path.filename().string() << ":" << lineNo << " unknown group '" << group << "'\n";
                continue;
            }
            if (!enabled)
                continue;

            uint32_t addr = 0, expected = 0, replacement = 0;
            if (!parseHex(addrText, addr) || !parseHex(expectedText, expected) || !parseHex(replacementText, replacement) ||
                (addr & 3) != 0)
            {
                std::cerr << "[shield] " << path.filename().string() << ":" << lineNo << " bad patch line\n";
                ++skipped;
                continue;
            }

            const uint32_t current = mem.read32(addr);
            if (current != expected)
            {
                std::cerr << "[shield] " << path.filename().string() << ":" << lineNo << " skipped: 0x" << std::hex << addr
                          << " holds 0x" << current << ", expected 0x" << expected << std::dec << "\n";
                ++skipped;
                continue;
            }
            mem.write32(addr, replacement);
            ++applied;
        }
        std::cout << "[shield] " << path.filename().string() << ": applied " << applied << ", skipped " << skipped << "\n";
    }

    void applyShield(PS2Runtime &runtime)
    {
        const auto &s = ps2_host::settings();
        std::cout << "[shield] The Shield (SLUS-21040) overrides: widescreen=" << s.widescreenHack
                  << " fps60=" << s.fps60Hack << " mouse_look=" << s.mouseLook << "\n";
        applyPatchFile(runtime);
        installCameraHook(runtime);
    }
}

// Matches by file name. Once you know your file's CRC32 (shield_scan prints it),
// put it in place of the last 0 so the fixes only ever apply to that exact build.
PS2_REGISTER_GAME_OVERRIDE("The Shield (USA)", "SLUS_210.40", 0, 0, shield_game::applyShield)
