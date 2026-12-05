#include "platform.h"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

namespace
{
    HANDLE g_process = nullptr;

    std::string lastErrorText()
    {
        const DWORD code = GetLastError();
        char *buffer = nullptr;
        FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, code, 0, reinterpret_cast<LPSTR>(&buffer), 0, nullptr);
        std::string text = buffer ? buffer : "unknown error";
        if (buffer)
            LocalFree(buffer);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();
        return text + " (" + std::to_string(code) + ")";
    }
}

namespace platform
{
    bool launchGame(const std::filesystem::path &exe,
                    const std::filesystem::path &elf,
                    const std::filesystem::path &workDir,
                    const std::filesystem::path &settingsFile,
                    std::string &error)
    {
        if (gameRunning())
        {
            error = "The game is already running.";
            return false;
        }

        // The child inherits this environment variable.
        SetEnvironmentVariableW(L"PS2X_SETTINGS", settingsFile.native().c_str());

        std::wstring commandLine = L"\"" + exe.native() + L"\" \"" + elf.native() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.native().c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                            workDir.native().c_str(), &si, &pi))
        {
            error = "Could not start " + exe.filename().string() + ": " + lastErrorText();
            return false;
        }
        CloseHandle(pi.hThread);
        g_process = pi.hProcess;
        return true;
    }

    bool gameRunning()
    {
        if (!g_process)
            return false;
        if (WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT)
            return true;
        CloseHandle(g_process);
        g_process = nullptr;
        return false;
    }

    void openPath(const std::filesystem::path &path)
    {
        ShellExecuteW(nullptr, L"open", path.native().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    std::filesystem::path systemFont(bool bold)
    {
        wchar_t windir[MAX_PATH] = {};
        if (!GetWindowsDirectoryW(windir, MAX_PATH))
            return {};
        std::filesystem::path p = std::filesystem::path(windir) / L"Fonts" / (bold ? L"segoeuib.ttf" : L"segoeui.ttf");
        return std::filesystem::exists(p) ? p : std::filesystem::path{};
    }
}

#else // POSIX, for building and testing the launcher off Windows

#include <cstdlib>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
    pid_t g_pid = 0;
}

namespace platform
{
    bool launchGame(const std::filesystem::path &exe,
                    const std::filesystem::path &elf,
                    const std::filesystem::path &workDir,
                    const std::filesystem::path &settingsFile,
                    std::string &error)
    {
        if (gameRunning())
        {
            error = "The game is already running.";
            return false;
        }
        const pid_t pid = fork();
        if (pid < 0)
        {
            error = "fork failed";
            return false;
        }
        if (pid == 0)
        {
            setenv("PS2X_SETTINGS", settingsFile.c_str(), 1);
            if (chdir(workDir.c_str()) != 0)
                _exit(127);
            execl(exe.c_str(), exe.c_str(), elf.c_str(), static_cast<char *>(nullptr));
            _exit(127);
        }
        g_pid = pid;
        return true;
    }

    bool gameRunning()
    {
        if (g_pid <= 0)
            return false;
        int status = 0;
        if (waitpid(g_pid, &status, WNOHANG) == 0)
            return true;
        g_pid = 0;
        return false;
    }

    void openPath(const std::filesystem::path &path)
    {
        const std::string cmd = "xdg-open '" + path.string() + "' >/dev/null 2>&1 &";
        [[maybe_unused]] int rc = std::system(cmd.c_str());
    }

    std::filesystem::path systemFont(bool bold)
    {
        const char *candidates[] = {
            bold ? "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" : "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            bold ? "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf" : "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        };
        for (const char *c : candidates)
        {
            if (std::filesystem::exists(c))
                return c;
        }
        return {};
    }
}

#endif
