# wetrecomp - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(wetrecomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fix git symlinks on Windows (libmspack in SDK uses symlinks)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_symlinks.cmake)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_optimizations.cmake)

# Build ReXGlue SDK from source (git submodule)
set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree" FORCE)

# Enable both graphics backends
if(WIN32)
    set(REXGLUE_USE_D3D12 ON CACHE BOOL "Enable D3D12 graphics backend")
    set(REXGLUE_USE_D3D11 ON CACHE BOOL "Enable D3D11 graphics backend [experimental]")
endif()
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Enable Vulkan graphics backend")

include(generated/rexglue.cmake)

# Sources
set(WETRECOMP_SOURCES
    src/main.cpp
    src/game_patches.cpp
    src/hud/swf_image.cpp
    src/menu/exit_game.cpp
    src/menu/scaleform/external_interface.cpp
    src/menu/scaleform/movie.cpp
    src/menu/scaleform/pointer.cpp
    src/menu/scaleform/resource_file.cpp
    src/settings/availability.cpp
    src/settings/catalog.cpp
    src/settings/compare/comparison.cpp
    src/settings/compare/controls.cpp
    src/settings/compare/guest_frame.cpp
    src/settings/compare/layout.cpp
    src/settings/compare/live_preview.cpp
    src/settings/compare/options.cpp
    src/settings/compare/painter.cpp
    src/settings/compare/pause_look_hook.cpp
    src/settings/compare/settle_timer.cpp
    src/settings/compare/text.cpp
    src/settings/compare/upscaler_status.cpp
    src/settings/compare/viewer.cpp
    src/settings/config_transaction.cpp
    src/settings/input/capture.cpp
    src/settings/session.cpp
    src/settings/persistence.cpp
    ${REXSDK_DIR}/src/launcher/launcher_manifest.cpp
    ${REXSDK_DIR}/src/launcher/launcher_bindings.cpp
    ${REXSDK_DIR}/src/launcher/launcher_settings.cpp
    src/diagnostics/issue_lifetimes.cpp
    src/physics/broadphase_pairs.cpp
    src/physics/havok_timing.cpp
    src/render/aspect_ratio.cpp
    src/render/display_refresh.cpp
    src/render/graphics_backend.cpp
    src/render/gpu_wait_hook.cpp
    src/render/native_memory_hook.cpp
    src/render/engine/engine.cpp
    src/render/engine/render_hooks.cpp
    src/render/shader_loading_hook.cpp
    src/render/engine/scene_probe.cpp
    src/platform/language_hook.cpp
    src/platform/skip_intro.cpp
    src/mod/mouse_look/mouse_look.cpp
    src/mod/mouse_look/hook.cpp
    src/mod/fov/fov_hook.cpp
    src/mod/fov/fov_settings.cpp
)

# Windows resources (icon)
if(WIN32)
    list(APPEND WETRECOMP_SOURCES
        src/wetrecomp.rc
    )
endif()

if(WIN32)
    add_executable(wetrecomp WIN32 ${WETRECOMP_SOURCES})
else()
    add_executable(wetrecomp ${WETRECOMP_SOURCES})
endif()

# GPU_PLUGINS xenos required for xenos rendering; without it rexgpu-xenosd.dll
# isn't staged next to the exe and the runtime fails to find the GPU plugin.
rexglue_setup_target(wetrecomp GPU_PLUGINS xenos native)
target_include_directories(wetrecomp PRIVATE
    "${REXSDK_DIR}/thirdparty/stb"
    "${REXSDK_DIR}/thirdparty/renderdoc"
    "${REXSDK_DIR}/src")

rexglue_add_launcher(wetrecomp ICON_RC src/wetrecomp.rc)

# SDL looks for this file (name set by settings/mapping.toml's
# hid_mappings_file) next to the exe at startup to fill in gamepads it
# doesn't already recognize. Sourced from
# https://github.com/mdqinc/SDL_GameControllerDB, see settings/README.md.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt")
    add_custom_command(TARGET wetrecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt"
                "$<TARGET_FILE_DIR:wetrecomp>/gamecontrollerdb.txt"
        COMMENT "Copying gamecontrollerdb.txt next to wetrecomp.exe")
endif()
