// ShieldLauncher: settings and start-up for the The Shield (PS2) recompilation.
//
// Writes ps2x_settings.ini next to itself (read by the patched PS2Recomp runtime
// and by src/game/shield_overrides.cpp) and starts ShieldRecomp.exe with the
// game's ELF from the extracted disc folder.

#include "imgui.h"
#include "platform.h"
#include "ps2_host_settings.h"
#include "raylib.h"
#include "rlImGui.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ps2_host;

namespace
{
    constexpr const char *kElfName = "SLUS_210.40";
#if defined(_WIN32)
    constexpr const char *kGameExe = "ShieldRecomp.exe";
#else
    constexpr const char *kGameExe = "ShieldRecomp";
#endif

    // ---- Look -------------------------------------------------------------------
    namespace col
    {
        const ImVec4 bg{0.059f, 0.067f, 0.082f, 1.0f};
        const ImVec4 sidebar{0.082f, 0.094f, 0.118f, 1.0f};
        const ImVec4 panel{0.106f, 0.122f, 0.153f, 1.0f};
        const ImVec4 panelHover{0.133f, 0.153f, 0.192f, 1.0f};
        const ImVec4 border{0.165f, 0.184f, 0.227f, 1.0f};
        const ImVec4 text{0.902f, 0.910f, 0.925f, 1.0f};
        const ImVec4 dim{0.545f, 0.576f, 0.631f, 1.0f};
        const ImVec4 accent{0.890f, 0.655f, 0.184f, 1.0f};
        const ImVec4 accentHover{0.941f, 0.722f, 0.282f, 1.0f};
        const ImVec4 accentActive{0.788f, 0.561f, 0.122f, 1.0f};
        const ImVec4 onAccent{0.067f, 0.059f, 0.039f, 1.0f};
        const ImVec4 good{0.298f, 0.765f, 0.541f, 1.0f};
        const ImVec4 bad{0.898f, 0.282f, 0.302f, 1.0f};
        const ImVec4 warn{0.890f, 0.655f, 0.184f, 1.0f};
    }

    ImFont *g_fontRegular = nullptr;
    ImFont *g_fontBold = nullptr;
    constexpr float kBaseFont = 17.0f;

    void applyTheme()
    {
        ImGuiStyle &s = ImGui::GetStyle();
        s.WindowRounding = 0.0f;
        s.ChildRounding = 10.0f;
        s.FrameRounding = 6.0f;
        s.PopupRounding = 8.0f;
        s.GrabRounding = 6.0f;
        s.TabRounding = 6.0f;
        s.WindowBorderSize = 0.0f;
        s.ChildBorderSize = 1.0f;
        s.FrameBorderSize = 0.0f;
        s.PopupBorderSize = 1.0f;
        s.WindowPadding = ImVec2(0.0f, 0.0f);
        s.FramePadding = ImVec2(10.0f, 7.0f);
        s.ItemSpacing = ImVec2(10.0f, 10.0f);
        s.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
        s.CellPadding = ImVec2(8.0f, 6.0f);
        s.ScrollbarSize = 12.0f;
        s.ScrollbarRounding = 6.0f;
        s.GrabMinSize = 14.0f;
        s.FontSizeBase = kBaseFont;

        ImVec4 *c = s.Colors;
        c[ImGuiCol_Text] = col::text;
        c[ImGuiCol_TextDisabled] = col::dim;
        c[ImGuiCol_WindowBg] = col::bg;
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg] = col::panel;
        c[ImGuiCol_Border] = col::border;
        c[ImGuiCol_FrameBg] = ImVec4(0.149f, 0.165f, 0.204f, 1.0f);
        c[ImGuiCol_FrameBgHovered] = ImVec4(0.180f, 0.200f, 0.247f, 1.0f);
        c[ImGuiCol_FrameBgActive] = ImVec4(0.204f, 0.227f, 0.278f, 1.0f);
        c[ImGuiCol_CheckMark] = col::accent;
        c[ImGuiCol_SliderGrab] = col::accent;
        c[ImGuiCol_SliderGrabActive] = col::accentHover;
        c[ImGuiCol_Button] = ImVec4(0.165f, 0.184f, 0.227f, 1.0f);
        c[ImGuiCol_ButtonHovered] = ImVec4(0.212f, 0.235f, 0.290f, 1.0f);
        c[ImGuiCol_ButtonActive] = ImVec4(0.251f, 0.278f, 0.341f, 1.0f);
        c[ImGuiCol_Header] = ImVec4(0.165f, 0.184f, 0.227f, 1.0f);
        c[ImGuiCol_HeaderHovered] = ImVec4(0.149f, 0.165f, 0.204f, 1.0f);
        c[ImGuiCol_HeaderActive] = ImVec4(0.180f, 0.200f, 0.247f, 1.0f);
        c[ImGuiCol_Separator] = col::border;
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = col::border;
        c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.02f);
        c[ImGuiCol_TableBorderLight] = col::border;
        c[ImGuiCol_TableBorderStrong] = col::border;
        c[ImGuiCol_TableHeaderBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
    }

    void loadFonts()
    {
        ImGuiIO &io = ImGui::GetIO();
        const fs::path regular = platform::systemFont(false);
        const fs::path bold = platform::systemFont(true);
        if (!regular.empty())
            g_fontRegular = io.Fonts->AddFontFromFileTTF(regular.string().c_str(), kBaseFont);
        if (!bold.empty())
            g_fontBold = io.Fonts->AddFontFromFileTTF(bold.string().c_str(), kBaseFont);
        if (!g_fontRegular)
            g_fontRegular = io.Fonts->AddFontDefault();
        if (!g_fontBold)
            g_fontBold = g_fontRegular;
        io.FontDefault = g_fontRegular;
    }

    // ---- Small helpers ----------------------------------------------------------
    // ImGui text and launcher.ini are UTF-8; std::filesystem paths are native.
    fs::path fromUtf8(const std::string &text)
    {
        return fs::path(std::u8string(text.begin(), text.end()));
    }

    std::string toUtf8(const fs::path &path)
    {
        const std::u8string u = path.u8string();
        return std::string(u.begin(), u.end());
    }

    uint32_t crc32File(const fs::path &path)
    {
        static std::array<uint32_t, 256> table = []
        {
            std::array<uint32_t, 256> t{};
            for (uint32_t i = 0; i < 256; ++i)
            {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k)
                    c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }();
        std::ifstream in(path, std::ios::binary);
        uint32_t c = 0xFFFFFFFFu;
        char buf[1 << 16];
        while (in)
        {
            in.read(buf, sizeof(buf));
            for (std::streamsize i = 0; i < in.gcount(); ++i)
                c = table[(c ^ static_cast<uint8_t>(buf[i])) & 0xFF] ^ (c >> 8);
        }
        return c ^ 0xFFFFFFFFu;
    }

    std::string trim(const std::string &v)
    {
        const auto b = v.find_first_not_of(" \t\r\n");
        if (b == std::string::npos)
            return "";
        const auto e = v.find_last_not_of(" \t\r\n");
        return v.substr(b, e - b + 1);
    }

    struct PatchCounts
    {
        int always = 0;
        int widescreen = 0;
        int fps60 = 0;
    };

    PatchCounts countPatches(const fs::path &file)
    {
        PatchCounts counts;
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line))
        {
            const auto cut = line.find_first_of("#;");
            if (cut != std::string::npos)
                line.resize(cut);
            std::istringstream fields(line);
            std::string group, a, b, c;
            if (!(fields >> group >> a >> b >> c))
                continue;
            if (group == "always")
                ++counts.always;
            else if (group == "widescreen")
                ++counts.widescreen;
            else if (group == "fps60")
                ++counts.fps60;
        }
        return counts;
    }

    struct GameCheck
    {
        bool dirExists = false;
        bool hasCnf = false;
        bool hasElf = false;
        uintmax_t elfSize = 0;
        uint32_t elfCrc = 0;
        size_t fileCount = 0;
    };

    GameCheck checkGameDir(const fs::path &dir)
    {
        GameCheck g;
        std::error_code ec;
        g.dirExists = fs::is_directory(dir, ec);
        if (!g.dirExists)
            return g;
        g.hasCnf = fs::exists(dir / "SYSTEM.CNF", ec);
        g.hasElf = fs::exists(dir / kElfName, ec);
        if (g.hasElf)
        {
            g.elfSize = fs::file_size(dir / kElfName, ec);
            g.elfCrc = crc32File(dir / kElfName);
        }
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        {
            if (it->is_regular_file(ec))
                ++g.fileCount;
        }
        return g;
    }

    struct Resolution
    {
        int w, h;
    };

    enum class Page
    {
        Play,
        Display,
        Controls,
        Files
    };

    struct Capture
    {
        bool active = false;
        bool openRequested = false;
        int skipFrames = 0;
        Binding *target = nullptr;
        int slot = 0;
        std::string label;
    };

    // ---- App state --------------------------------------------------------------
    struct App
    {
        fs::path appDir;
        fs::path settingsFile;
        fs::path launcherFile;
        fs::path gameExe;
        fs::path patchFile;
        fs::path gameDir;
        bool closeOnLaunch = false;

        Settings settings;
        bool settingsDirty = false;
        bool launcherDirty = false;

        GameCheck game;
        PatchCounts patches;
        std::vector<Resolution> resolutions;

        Page page = Page::Play;
        Capture capture;
        std::string status;
        bool statusError = false;
        bool quit = false;
        char gameDirBuf[1024] = {};
    };

    void setStatus(App &app, const std::string &text, bool error = false)
    {
        app.status = text;
        app.statusError = error;
    }

    void loadLauncherConfig(App &app)
    {
        std::ifstream in(app.launcherFile);
        std::string line;
        while (std::getline(in, line))
        {
            const auto eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            const std::string key = trim(line.substr(0, eq));
            const std::string value = trim(line.substr(eq + 1));
            if (key == "game_dir" && !value.empty())
                app.gameDir = fromUtf8(value);
            else if (key == "close_on_launch")
                app.closeOnLaunch = (value == "1");
        }
    }

    void saveLauncherConfig(const App &app)
    {
        std::ofstream out(app.launcherFile, std::ios::trunc);
        out << "game_dir = " << toUtf8(app.gameDir) << "\n";
        out << "close_on_launch = " << (app.closeOnLaunch ? 1 : 0) << "\n";
    }

    fs::path defaultGameDir(const fs::path &appDir)
    {
        const fs::path candidates[] = {appDir / "game", appDir.parent_path() / "game"};
        for (const auto &c : candidates)
        {
            std::error_code ec;
            if (fs::exists(c / kElfName, ec))
                return c.lexically_normal();
        }
        return (appDir.parent_path() / "game").lexically_normal();
    }

    void refresh(App &app)
    {
        app.game = checkGameDir(app.gameDir);
        app.patches = countPatches(app.patchFile);
        const std::string dir = toUtf8(app.gameDir);
        std::snprintf(app.gameDirBuf, sizeof(app.gameDirBuf), "%s", dir.c_str());
    }

    void buildResolutions(App &app)
    {
        const int monitor = GetCurrentMonitor();
        const int mw = GetMonitorWidth(monitor);
        const int mh = GetMonitorHeight(monitor);
        const Resolution common[] = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440},
                                     {3440, 1440}, {3840, 2160}, {1024, 768}, {1440, 1080}, {1600, 1200}};
        if (mw > 0 && mh > 0)
            app.resolutions.push_back({mw, mh});
        for (const auto &r : common)
        {
            const bool fits = (mw <= 0) || (r.w <= mw && r.h <= mh);
            const bool dup = std::any_of(app.resolutions.begin(), app.resolutions.end(),
                                         [&](const Resolution &x)
                                         { return x.w == r.w && x.h == r.h; });
            if (fits && !dup)
                app.resolutions.push_back(r);
        }
    }

    bool readyToPlay(const App &app, std::string *why = nullptr)
    {
        std::error_code ec;
        if (!fs::exists(app.gameExe, ec))
        {
            if (why)
                *why = std::string(kGameExe) + " is missing. Run scripts\\recompile.ps1.";
            return false;
        }
        if (!app.game.hasElf)
        {
            if (why)
                *why = "Game files not found. Set the folder on the Game files page.";
            return false;
        }
        return true;
    }

    void launch(App &app)
    {
        std::string why;
        if (!readyToPlay(app, &why))
        {
            setStatus(app, why, true);
            return;
        }
        if (!saveSettingsFile(app.settingsFile.string(), app.settings))
        {
            setStatus(app, "Could not write " + app.settingsFile.filename().string(), true);
            return;
        }
        app.settingsDirty = false;
        std::string error;
        if (!platform::launchGame(app.gameExe, app.gameDir / kElfName, app.appDir, app.settingsFile, error))
        {
            setStatus(app, error, true);
            return;
        }
        setStatus(app, "Game started.");
        if (app.closeOnLaunch)
            app.quit = true;
    }

    // ---- Widgets ----------------------------------------------------------------
    void textDim(const char *text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, col::dim);
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    }

    void heading(const char *text, float size = 28.0f)
    {
        ImGui::PushFont(g_fontBold, size);
        ImGui::TextUnformatted(text);
        ImGui::PopFont();
    }

    void sectionLabel(const char *text)
    {
        ImGui::PushFont(g_fontBold, 13.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, col::dim);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    bool beginCard(const char *id)
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, col::panel);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
        const bool open = ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        return open;
    }

    void endCard()
    {
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void statusDot(const ImVec4 &color)
    {
        const float h = ImGui::GetTextLineHeight();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5.0f, p.y + h * 0.5f), 5.0f, ImGui::GetColorU32(color));
        ImGui::Dummy(ImVec2(12.0f, h));
        ImGui::SameLine();
    }

    void statusRow(const char *label, const ImVec4 &color, const std::string &detail)
    {
        statusDot(color);
        ImGui::TextUnformatted(label);
        ImGui::SameLine(210.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, col::dim);
        ImGui::TextUnformatted(detail.c_str());
        ImGui::PopStyleColor();
    }

    bool accentButton(const char *label, const ImVec2 &size, bool enabled = true)
    {
        ImGui::BeginDisabled(!enabled);
        ImGui::PushStyleColor(ImGuiCol_Button, col::accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col::accentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, col::accentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, col::onAccent);
        ImGui::PushFont(g_fontBold, 19.0f);
        const bool pressed = ImGui::Button(label, size);
        ImGui::PopFont();
        ImGui::PopStyleColor(4);
        ImGui::EndDisabled();
        return pressed;
    }

    bool checkbox(App &app, const char *label, bool *value)
    {
        const bool changed = ImGui::Checkbox(label, value);
        app.settingsDirty |= changed;
        return changed;
    }

    template <typename E>
    void radio(App &app, const char *label, E *value, E option)
    {
        if (ImGui::RadioButton(label, *value == option))
        {
            *value = option;
            app.settingsDirty = true;
        }
    }

    // ---- Pages ------------------------------------------------------------------
    std::string resolutionText(int w, int h) { return std::to_string(w) + " x " + std::to_string(h); }

    const char *windowModeText(WindowMode m)
    {
        switch (m)
        {
        case WindowMode::Borderless:
            return "borderless fullscreen";
        case WindowMode::Fullscreen:
            return "exclusive fullscreen";
        default:
            return "windowed";
        }
    }

    const char *aspectText(AspectMode a)
    {
        switch (a)
        {
        case AspectMode::Wide16x9:
            return "16:9";
        case AspectMode::Stretch:
            return "stretched";
        default:
            return "4:3";
        }
    }

    void pagePlay(App &app)
    {
        heading("Ready when you are");
        textDim("The Shield, recompiled from the PS2 version (USA, SLUS-21040) to run natively on your PC.");
        ImGui::Dummy(ImVec2(0, 6));

        std::error_code ec;
        const bool exeOk = fs::exists(app.gameExe, ec);
        if (beginCard("##status"))
        {
            sectionLabel("STATUS");
            statusRow("Game files", app.game.hasElf ? col::good : col::bad,
                      app.game.hasElf ? std::to_string(app.game.fileCount) + " files in " + toUtf8(app.gameDir.filename())
                                      : std::string("not found - see Game files"));
            statusRow("Recompiled game", exeOk ? col::good : col::bad,
                      exeOk ? std::string(kGameExe) : std::string("not built - run scripts\\recompile.ps1"));
            statusRow("Display", col::good,
                      resolutionText(app.settings.windowWidth, app.settings.windowHeight) + ", " +
                          windowModeText(app.settings.windowMode) + ", " + aspectText(app.settings.aspect));
            if (app.settings.widescreenHack)
                statusRow("Widescreen", app.patches.widescreen ? col::good : col::warn,
                          app.patches.widescreen ? std::to_string(app.patches.widescreen) + " patch(es) active"
                                                 : std::string("on, but no patches defined yet"));
            else
                statusRow("Widescreen", col::dim, "off");
            if (app.settings.fps60Hack)
                statusRow("60 FPS", app.patches.fps60 ? col::good : col::warn,
                          app.patches.fps60 ? std::to_string(app.patches.fps60) + " patch(es) active"
                                            : std::string("on, but no patches defined yet"));
            else
                statusRow("60 FPS", col::dim, "off");
            statusRow("Mouse look", app.settings.mouseLook ? col::good : col::dim,
                      app.settings.mouseLook ? "on, sensitivity " + std::to_string(app.settings.mouseSensitivity).substr(0, 4)
                                             : std::string("off"));
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (beginCard("##keys"))
        {
            sectionLabel("IN GAME");
            textDim("F10 frees or recaptures the mouse.  F11 toggles fullscreen.  Click the window to capture the mouse again.");
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Checkbox("Close the launcher when the game starts", &app.closeOnLaunch))
            app.launcherDirty = true;
    }

    void pageDisplay(App &app)
    {
        Settings &s = app.settings;
        heading("Display");
        ImGui::Dummy(ImVec2(0, 4));

        if (beginCard("##window"))
        {
            sectionLabel("WINDOW");
            int current = -1;
            for (size_t i = 0; i < app.resolutions.size(); ++i)
            {
                if (app.resolutions[i].w == s.windowWidth && app.resolutions[i].h == s.windowHeight)
                    current = static_cast<int>(i);
            }
            const std::string preview = current >= 0 ? resolutionText(s.windowWidth, s.windowHeight) +
                                                           (current == 0 ? "  (your screen)" : "")
                                                     : resolutionText(s.windowWidth, s.windowHeight) + "  (custom)";
            ImGui::SetNextItemWidth(260.0f);
            if (ImGui::BeginCombo("Resolution", preview.c_str()))
            {
                for (size_t i = 0; i < app.resolutions.size(); ++i)
                {
                    const auto &r = app.resolutions[i];
                    const std::string label = resolutionText(r.w, r.h) + (i == 0 ? "  (your screen)" : "");
                    if (ImGui::Selectable(label.c_str(), static_cast<int>(i) == current))
                    {
                        s.windowWidth = r.w;
                        s.windowHeight = r.h;
                        app.settingsDirty = true;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::InputInt("##w", &s.windowWidth, 0))
            {
                s.windowWidth = std::clamp(s.windowWidth, 320, 15360);
                app.settingsDirty = true;
            }
            ImGui::SameLine();
            ImGui::TextUnformatted("x");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::InputInt("Custom size", &s.windowHeight, 0))
            {
                s.windowHeight = std::clamp(s.windowHeight, 240, 8640);
                app.settingsDirty = true;
            }

            ImGui::Dummy(ImVec2(0, 2));
            radio(app, "Windowed", &s.windowMode, WindowMode::Windowed);
            ImGui::SameLine();
            radio(app, "Borderless fullscreen", &s.windowMode, WindowMode::Borderless);
            ImGui::SameLine();
            radio(app, "Exclusive fullscreen", &s.windowMode, WindowMode::Fullscreen);
            checkbox(app, "VSync", &s.vsync);
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (beginCard("##picture"))
        {
            sectionLabel("PICTURE");
            radio(app, "4:3 (original)", &s.aspect, AspectMode::Standard4x3);
            ImGui::SameLine();
            radio(app, "16:9", &s.aspect, AspectMode::Wide16x9);
            ImGui::SameLine();
            radio(app, "Stretch to window", &s.aspect, AspectMode::Stretch);
            checkbox(app, "Smooth scaling", &s.smoothScaling);
            textDim("The game currently draws at the PS2's 640x448 and is scaled up to your window. "
                    "Rendering the 3D at your full resolution needs a GPU renderer in the runtime, which is planned.");
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (beginCard("##enh"))
        {
            sectionLabel("ENHANCEMENTS (EXPERIMENTAL)");
            if (checkbox(app, "Widescreen", &s.widescreenHack))
            {
                if (s.widescreenHack)
                    s.aspect = AspectMode::Wide16x9;
                else if (s.aspect == AspectMode::Wide16x9)
                    s.aspect = AspectMode::Standard4x3;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%d patch%s)", app.patches.widescreen, app.patches.widescreen == 1 ? "" : "es");
            textDim("Widens the 3D view instead of stretching it. Uses the widescreen patches in runtime_patches.ini.");

            checkbox(app, "60 FPS", &s.fps60Hack);
            ImGui::SameLine();
            ImGui::TextDisabled("(%d patch%s)", app.patches.fps60, app.patches.fps60 == 1 ? "" : "es");
            textDim("Doubles the game's frame rate. Uses the fps60 patches in runtime_patches.ini.");

            if (app.patches.widescreen == 0 || app.patches.fps60 == 0)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, col::warn);
                ImGui::TextWrapped("Patches for these are still being found for this game. Until then the options do nothing. "
                                   "docs\\REVERSING_GUIDE.md explains how to find them.");
                ImGui::PopStyleColor();
            }
        }
        endCard();
    }

    void bindingButton(App &app, Binding &binding, int slot, const std::string &label, const char *id)
    {
        const int code = binding[slot];
        std::string text = code ? inputName(code) : std::string("-");
        std::replace(text.begin(), text.end(), '_', ' ');
        ImGui::PushID(id);
        ImGui::PushID(slot);
        if (ImGui::Button(text.c_str(), ImVec2(-FLT_MIN, 0)))
        {
            app.capture.active = true;
            app.capture.skipFrames = 2;
            app.capture.target = &binding;
            app.capture.slot = slot;
            app.capture.label = label;
            app.capture.openRequested = true;
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        {
            binding[slot] = 0;
            app.settingsDirty = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Click to change. Right-click to clear.");
        ImGui::PopID();
        ImGui::PopID();
    }

    void captureInput(App &app)
    {
        Capture &cap = app.capture;
        if (!cap.active)
            return;
        if (cap.skipFrames > 0)
        {
            --cap.skipFrames;
            return;
        }
        for (const auto &entry : inputNames())
        {
            if (entry.code >= kMouseBase)
                continue;
            if (IsKeyPressed(entry.code))
            {
                (*cap.target)[cap.slot] = entry.code;
                app.settingsDirty = true;
                cap.active = false;
                return;
            }
        }
    }

    void captureModal(App &app)
    {
        if (app.capture.openRequested)
        {
            ImGui::OpenPopup("##capture");
            app.capture.openRequested = false;
        }
        ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 18.0f));
        if (ImGui::BeginPopupModal("##capture", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
        {
            Capture &cap = app.capture;
            heading(cap.label.c_str(), 22.0f);
            textDim("Press a key, or click a mouse button inside the box.");
            ImGui::Dummy(ImVec2(0, 4));

            const ImVec2 boxSize(-FLT_MIN, 90.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, col::bg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col::panelHover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, col::panelHover);
            ImGui::Button("Click here with any mouse button", boxSize);
            const bool boxHovered = ImGui::IsItemHovered();
            ImGui::PopStyleColor(3);

            if (cap.active && cap.skipFrames == 0 && boxHovered)
            {
                const int buttons[] = {MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT, MOUSE_BUTTON_MIDDLE, MOUSE_BUTTON_SIDE,
                                       MOUSE_BUTTON_EXTRA, MOUSE_BUTTON_FORWARD, MOUSE_BUTTON_BACK};
                for (int b : buttons)
                {
                    if (IsMouseButtonPressed(b))
                    {
                        (*cap.target)[cap.slot] = kMouseBase + b;
                        app.settingsDirty = true;
                        cap.active = false;
                        break;
                    }
                }
            }

            ImGui::Dummy(ImVec2(0, 4));
            if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f)))
                cap.active = false;
            if (!cap.active)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    }

    void pageControls(App &app)
    {
        Settings &s = app.settings;
        heading("Controls");
        textDim("Controllers work without setup: an Xbox-style pad maps to the PS2 layout. Keyboard and mouse are set here.");
        ImGui::Dummy(ImVec2(0, 4));

        if (beginCard("##mouse"))
        {
            sectionLabel("MOUSE");
            checkbox(app, "Mouse look", &s.mouseLook);
            ImGui::SameLine(0.0f, 30.0f);
            checkbox(app, "Invert vertical", &s.invertY);
            ImGui::SameLine(0.0f, 30.0f);
            checkbox(app, "Capture the mouse in game", &s.captureMouse);
            ImGui::SetNextItemWidth(300.0f);
            app.settingsDirty |= ImGui::SliderFloat("Sensitivity", &s.mouseSensitivity, 0.1f, 5.0f, "%.2f");
            ImGui::SetNextItemWidth(300.0f);
            app.settingsDirty |= ImGui::SliderFloat("Deadzone boost", &s.mouseDeadzoneComp, 0.0f, 0.5f, "%.2f");
            textDim("Mouse movement drives the right stick. Raise the deadzone boost if small movements do nothing.");
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (beginCard("##binds"))
        {
            sectionLabel("KEYBOARD AND MOUSE BUTTONS");
            const int order[] = {BTN_CROSS, BTN_CIRCLE, BTN_SQUARE, BTN_TRIANGLE, BTN_L1, BTN_R1, BTN_L2, BTN_R2,
                                 BTN_L3, BTN_R3, BTN_START, BTN_SELECT, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT};
            const char *dirLabels[DIR_COUNT] = {"up", "down", "left", "right"};

            if (ImGui::BeginTable("##bindtable", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame))
            {
                ImGui::TableSetupColumn("PS2", ImGuiTableColumnFlags_WidthFixed, 190.0f);
                ImGui::TableSetupColumn("Primary");
                ImGui::TableSetupColumn("Secondary");
                ImGui::TableHeadersRow();

                auto row = [&](const std::string &label, Binding &binding, const std::string &id)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(label.c_str());
                    for (int slot = 0; slot < kBindingsPerAction; ++slot)
                    {
                        ImGui::TableNextColumn();
                        bindingButton(app, binding, slot, label, id.c_str());
                    }
                };

                for (int b : order)
                    row(buttonLabel(b), s.buttons[b], std::string("b") + buttonKey(b));
                for (int d = 0; d < DIR_COUNT; ++d)
                    row(std::string("Left stick ") + dirLabels[d], s.leftStick[d], std::string("ls") + dirKey(d));
                for (int d = 0; d < DIR_COUNT; ++d)
                    row(std::string("Right stick ") + dirLabels[d], s.rightStick[d], std::string("rs") + dirKey(d));
                ImGui::EndTable();
            }
            ImGui::Dummy(ImVec2(0, 2));
            if (ImGui::Button("Reset bindings to defaults"))
            {
                applyDefaultBindings(s);
                app.settingsDirty = true;
            }
            ImGui::SameLine();
            textDim("Defaults are a starting point; match them to the game's own controls.");
        }
        endCard();
        captureModal(app);
    }

    void pageFiles(App &app)
    {
        heading("Game files");
        textDim("The folder scripts\\extract_iso.ps1 copied your disc into. The game reads all its data from here.");
        ImGui::Dummy(ImVec2(0, 4));

        if (beginCard("##folder"))
        {
            sectionLabel("GAME FOLDER");
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputText("##gamedir", app.gameDirBuf, sizeof(app.gameDirBuf));
            if (ImGui::Button("Use this folder"))
            {
                app.gameDir = fromUtf8(std::string(app.gameDirBuf));
                app.launcherDirty = true;
                refresh(app);
                setStatus(app, app.game.hasElf ? "Game folder set." : "No SLUS_210.40 in that folder.", !app.game.hasElf);
            }
            ImGui::SameLine();
            if (ImGui::Button("Default"))
            {
                app.gameDir = defaultGameDir(app.appDir);
                app.launcherDirty = true;
                refresh(app);
            }
            ImGui::SameLine();
            if (ImGui::Button("Open folder"))
                platform::openPath(app.gameDir);
            ImGui::SameLine();
            if (ImGui::Button("Rescan"))
                refresh(app);

            ImGui::Dummy(ImVec2(0, 2));
            const GameCheck &g = app.game;
            statusRow("Folder", g.dirExists ? col::good : col::bad, g.dirExists ? std::to_string(g.fileCount) + " files" : "does not exist");
            statusRow("SYSTEM.CNF", g.hasCnf ? col::good : col::bad, g.hasCnf ? "found" : "missing");
            char crc[32];
            std::snprintf(crc, sizeof(crc), "%08X", g.elfCrc);
            statusRow(kElfName, g.hasElf ? col::good : col::bad,
                      g.hasElf ? std::to_string(g.elfSize) + " bytes, CRC32 " + crc : std::string("missing"));
        }
        endCard();

        ImGui::Dummy(ImVec2(0, 4));
        if (beginCard("##other"))
        {
            sectionLabel("PROJECT FILES");
            std::error_code ec;
            const bool exeOk = fs::exists(app.gameExe, ec);
            statusRow(kGameExe, exeOk ? col::good : col::bad, exeOk ? "found" : "missing, run scripts\\recompile.ps1");

            statusRow("runtime_patches.ini", fs::exists(app.patchFile, ec) ? col::good : col::warn,
                      std::to_string(app.patches.widescreen) + " widescreen, " + std::to_string(app.patches.fps60) +
                          " fps60, " + std::to_string(app.patches.always) + " always");
            ImGui::SameLine();
            if (ImGui::SmallButton("Edit##patches"))
                platform::openPath(app.patchFile);

            statusRow("ps2x_settings.ini", col::good, "written by this launcher");
            ImGui::SameLine();
            if (ImGui::SmallButton("Edit##settings"))
            {
                saveSettingsFile(app.settingsFile.string(), app.settings);
                platform::openPath(app.settingsFile);
            }
        }
        endCard();
    }

    // ---- Frame ------------------------------------------------------------------
    void navItem(App &app, const char *label, Page page)
    {
        const bool selected = app.page == page;
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Header, col::panel);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, col::panelHover);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, col::panelHover);
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? col::text : col::dim);
        const ImVec2 start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(label, selected, 0, ImVec2(0, 38.0f)))
            app.page = page;
        if (selected)
        {
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(start.x - 22.0f, start.y + 8.0f), ImVec2(start.x - 18.0f, start.y + 30.0f),
                                                      ImGui::GetColorU32(col::accent), 2.0f);
        }
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
    }

    void drawFrame(App &app)
    {
        const ImGuiViewport *vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        // Sidebar
        const float sidebarWidth = 236.0f;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, col::sidebar);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f, 26.0f));
        ImGui::BeginChild("##sidebar", ImVec2(sidebarWidth, 0), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
        {
            ImGui::PushFont(g_fontBold, 30.0f);
            ImGui::TextUnformatted("THE SHIELD");
            ImGui::PopFont();
            ImGui::PushFont(g_fontBold, 13.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, col::accent);
            ImGui::TextUnformatted("PC RECOMPILATION");
            ImGui::PopStyleColor();
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(0, 18));

            navItem(app, "Play", Page::Play);
            navItem(app, "Display", Page::Display);
            navItem(app, "Controls", Page::Controls);
            navItem(app, "Game files", Page::Files);

            const float footerY = ImGui::GetWindowHeight() - 60.0f;
            if (ImGui::GetCursorPosY() < footerY)
                ImGui::SetCursorPosY(footerY);
            ImGui::PushStyleColor(ImGuiCol_Text, col::dim);
            ImGui::PushFont(nullptr, 13.0f);
            ImGui::TextUnformatted("SLUS-21040 (USA)");
            ImGui::TextUnformatted("Built on PS2Recomp");
            ImGui::PopFont();
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();

        ImGui::SameLine(0.0f, 0.0f);

        // Content + footer
        ImGui::BeginGroup();
        const float footerHeight = 76.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(34.0f, 28.0f));
        ImGui::BeginChild("##content", ImVec2(0, -footerHeight), ImGuiChildFlags_AlwaysUseWindowPadding);
        switch (app.page)
        {
        case Page::Play:
            pagePlay(app);
            break;
        case Page::Display:
            pageDisplay(app);
            break;
        case Page::Controls:
            pageControls(app);
            break;
        case Page::Files:
            pageFiles(app);
            break;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, col::sidebar);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(34.0f, 16.0f));
        ImGui::BeginChild("##footer", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
        {
            const bool running = platform::gameRunning();
            std::string why;
            const bool ready = readyToPlay(app, &why);
            const float buttonWidth = 190.0f;
            const float buttonHeight = 44.0f;

            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - ImGui::GetTextLineHeight()) * 0.5f);
            const std::string &message = running ? std::string("The game is running.") : (!app.status.empty() ? app.status : why);
            const ImVec4 messageColor = running ? col::good : (app.statusError || (!ready && app.status.empty()) ? col::bad : col::dim);
            ImGui::PushStyleColor(ImGuiCol_Text, messageColor);
            ImGui::TextUnformatted(message.c_str());
            ImGui::PopStyleColor();

            ImGui::SameLine(ImGui::GetWindowWidth() - buttonWidth - 34.0f);
            ImGui::SetCursorPosY((ImGui::GetWindowHeight() - buttonHeight) * 0.5f);
            if (accentButton(running ? "RUNNING" : "PLAY", ImVec2(buttonWidth, buttonHeight), ready && !running))
                launch(app);
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
        ImGui::EndGroup();

        ImGui::End();
    }
}

int main()
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1060, 700, "The Shield - Recomp Launcher");
    SetWindowMinSize(940, 620);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    App app;
    app.appDir = fs::path(GetApplicationDirectory());
    app.settingsFile = app.appDir / "ps2x_settings.ini";
    app.launcherFile = app.appDir / "launcher.ini";
    app.gameExe = app.appDir / kGameExe;
    app.patchFile = app.appDir / "runtime_patches.ini";

    bool found = false;
    app.settings = loadSettingsFile(app.settingsFile.string(), &found);
    loadLauncherConfig(app);
    if (app.gameDir.empty())
        app.gameDir = defaultGameDir(app.appDir);
    buildResolutions(app);
    if (!found)
    {
        // First run: start at the screen's own resolution, borderless.
        if (!app.resolutions.empty())
        {
            app.settings.windowWidth = app.resolutions.front().w;
            app.settings.windowHeight = app.resolutions.front().h;
            app.settings.windowMode = WindowMode::Borderless;
        }
        app.settingsDirty = true;
    }
    refresh(app);

    rlImGuiSetup(true);
    ImGui::GetIO().IniFilename = nullptr;
    loadFonts();
    applyTheme();

    double lastRefresh = GetTime();
    while (!WindowShouldClose() && !app.quit)
    {
        captureInput(app);

        // Pick up edits to runtime_patches.ini made while the launcher is open.
        if (GetTime() - lastRefresh > 2.0)
        {
            app.patches = countPatches(app.patchFile);
            lastRefresh = GetTime();
        }

        BeginDrawing();
        ClearBackground(Color{15, 17, 21, 255});
        rlImGuiBegin();
        drawFrame(app);
        rlImGuiEnd();
        EndDrawing();

        if (app.settingsDirty)
        {
            if (saveSettingsFile(app.settingsFile.string(), app.settings))
                app.settingsDirty = false;
            else
                setStatus(app, "Could not save " + app.settingsFile.filename().string(), true);
        }
        if (app.launcherDirty)
        {
            saveLauncherConfig(app);
            app.launcherDirty = false;
        }
    }

    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
