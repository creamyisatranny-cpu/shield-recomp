cmake_minimum_required(VERSION 3.21)
project(ShieldRecomp LANGUAGES C CXX)

# Builds this project's own tools:
#   shield_scan     ELF summary + widescreen candidate finder
#   ShieldLauncher  settings and start-up UI
# The game exe itself is built inside external/PS2Recomp by scripts/recompile.ps1.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SHIELD_BUILD_LAUNCHER "Build ShieldLauncher (fetches raylib and Dear ImGui)" ON)

add_executable(shield_scan tools/shield_scan/shield_scan.cpp)

if(SHIELD_BUILD_LAUNCHER)
    set(PS2X_RUNTIME_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/external/PS2Recomp/ps2xRuntime/include")
    if(NOT EXISTS "${PS2X_RUNTIME_INCLUDE}/ps2_host_settings.h")
        message(FATAL_ERROR
            "external/PS2Recomp is missing or unpatched. Run scripts/setup.ps1 first "
            "(or configure with -DSHIELD_BUILD_LAUNCHER=OFF to build only shield_scan).")
    endif()

    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

    # Same versions PS2Recomp's runtime uses.
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE)
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.7-docking
        GIT_SHALLOW TRUE)
    FetchContent_Declare(rlimgui
        GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
        GIT_TAG Raylib_5_5
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
    FetchContent_Populate(imgui)
    FetchContent_Populate(rlimgui)

    add_executable(ShieldLauncher WIN32
        launcher/main.cpp
        launcher/platform.cpp
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${rlimgui_SOURCE_DIR}/rlImGui.cpp)
    target_include_directories(ShieldLauncher PRIVATE
        launcher
        ${imgui_SOURCE_DIR}
        ${rlimgui_SOURCE_DIR}
        ${PS2X_RUNTIME_INCLUDE})
    target_link_libraries(ShieldLauncher PRIVATE raylib)

    if(MSVC)
        # WIN32 app without a console, but keep the standard main() entry point.
        target_link_options(ShieldLauncher PRIVATE /ENTRY:mainCRTStartup)
        target_compile_definitions(ShieldLauncher PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endif()
