#pragma once

// OS-specific bits for the launcher, kept out of main.cpp because <windows.h>
// clashes with raylib names (CloseWindow, DrawText, Rectangle, ...).

#include <filesystem>
#include <string>

namespace platform
{
    // Starts `exe elf` in `workDir` with PS2X_SETTINGS pointing at settingsFile.
    bool launchGame(const std::filesystem::path &exe,
                    const std::filesystem::path &elf,
                    const std::filesystem::path &workDir,
                    const std::filesystem::path &settingsFile,
                    std::string &error);

    // True while the last launched game is still running.
    bool gameRunning();

    // Opens a folder or file with the system's default handler.
    void openPath(const std::filesystem::path &path);

    // Path to a font that ships with the OS, or empty.
    std::filesystem::path systemFont(bool bold);
}
