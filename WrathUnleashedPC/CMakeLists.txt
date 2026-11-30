cmake_minimum_required(VERSION 3.20)

# ============================================================================
# YOUR_GAME_NAME - Static Recompilation
#
# Copy this template to your game project root and customize:
#   1. Change the project name below
#   2. Set XBOXRECOMP_DIR to where you cloned xboxrecomp
#   3. Adjust source file lists as you add game-specific code
#   4. Add any game-specific compile definitions or link libraries
# ============================================================================

project(WrathUnleashedPC C CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Common definitions
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

# â”€â”€ xboxrecomp toolkit â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
#
# Option A: xboxrecomp as a subdirectory (simplest)
#   Place xboxrecomp/ next to your game project and use a relative path.
#
# Option B: find_package (if you install xboxrecomp system-wide)
#   find_package(xboxrecomp REQUIRED)
#
# Adjust this path to point to your xboxrecomp clone:
set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../xboxrecomp" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")

# Add xboxrecomp as a subdirectory -- this builds all 6 runtime libraries
# and provides the 'xboxrecomp' umbrella target to link against.
add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)

# â”€â”€ Recompiled game executable â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

# Collect generated recompiled code.
# The recomp pipeline outputs files into src/recomp/gen/.
# With --split 1000, you get gen_0000.c, gen_0001.c, etc.
# CONFIGURE_DEPENDS so re-running the recompiler picks up added/removed files
# without a manual re-configure. A plain GLOB is evaluated once at configure
# time, so a newly generated file (an extra chunk, recomp_stubs_unresolved.c)
# is silently left out of the build and shows up as unresolved externals.
file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "src/recomp/gen/*.c")

# Core game sources
set(GAME_SOURCES
    src/main.c
    src/persistent_window.c
    src/pc_discord.c
    src/pc_button_prompts.c
    src/pc_menu_mouse.c
    src/pc_netlab.c
    src/pc_steam_ipc.c
    src/pc_online_menu.c
    src/recomp_manual.c
    src/recomp_menu_missing.c
    # Add game-specific sources here, e.g.:
    # src/asset_loader.c
    # src/custom_renderer.c
)

# The recomp pipeline also generates a dispatch header and function declarations.
# These are included by the generated .c files:
#   src/recomp/gen/recomp_funcs.h    - extern declarations for all recompiled functions
#   src/recomp/recomp_dispatch.h     - binary search dispatch table
#   src/recomp/recomp_types.h        - register model, ICALL macros, MEM helpers

add_executable(${PROJECT_NAME}
    ${GAME_SOURCES}
    ${RECOMP_GEN_SOURCES}
)
if(WIN32)
    target_link_options(${PROJECT_NAME} PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    target_sources(${PROJECT_NAME} PRIVATE assets/wrath.rc)
endif()

# Link against the xboxrecomp umbrella target (all 6 runtime libraries)
  target_link_libraries(${PROJECT_NAME} PRIVATE xboxrecomp ws2_32 bcrypt iphlpapi shell32)
# Valve's SDK remains outside the source tree; package only its runtime DLL.
set(STEAMWORKS_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../steamworks_sdk_165/sdk" CACHE PATH "Steamworks SDK root")
if(EXISTS "${STEAMWORKS_SDK}/public/steam/steam_api.h")
    add_executable(WrathSteam src/pc_steam_broker.cpp)
    target_compile_features(WrathSteam PRIVATE cxx_std_17)
    set_property(TARGET WrathSteam PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_include_directories(WrathSteam PRIVATE "${STEAMWORKS_SDK}/public")
    target_link_libraries(WrathSteam PRIVATE "${STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.lib" ws2_32 winmm)
    target_link_options(WrathSteam PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    add_custom_command(TARGET WrathSteam POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.dll" "$<TARGET_FILE_DIR:WrathSteam>/steam_api64.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/assets/steam_appid.txt" "$<TARGET_FILE_DIR:WrathSteam>/steam_appid.txt")
    add_dependencies(${PROJECT_NAME} WrathSteam)
    add_executable(wrath_steam_smoke EXCLUDE_FROM_ALL tests/steam_smoke.c src/pc_steam_ipc.c)
    target_include_directories(wrath_steam_smoke PRIVATE src)
    add_dependencies(wrath_steam_smoke WrathSteam)
endif()
add_executable(wrath_netlab_endpoint EXCLUDE_FROM_ALL tests/netlab_endpoint.c src/pc_netlab.c)
add_executable(wrath_board_move_guard EXCLUDE_FROM_ALL tests/board_move_guard.c)
add_executable(wrath_temple_healing_regression EXCLUDE_FROM_ALL tests/temple_healing_regression.c)
target_link_libraries(wrath_netlab_endpoint PRIVATE ws2_32 winmm)
add_executable(wrath_movie_regression EXCLUDE_FROM_ALL tests/movie_playback_regression.c ${XBOXRECOMP_DIR}/src/video/video_embedded.c)
target_compile_definitions(wrath_movie_regression PRIVATE WRATH_FMV_SMOKE_MS=2000)
target_link_libraries(wrath_movie_regression PRIVATE mfplay mfuuid ole32)
add_executable(wrath_movie_mouse_regression EXCLUDE_FROM_ALL tests/movie_mouse_regression.c ${XBOXRECOMP_DIR}/src/video/video_embedded.c)
target_link_libraries(wrath_movie_mouse_regression PRIVATE mfplay mfuuid ole32)

add_executable(wrath_runtime_regression EXCLUDE_FROM_ALL tests/runtime_regression.c)
target_include_directories(wrath_runtime_regression PRIVATE ${XBOXRECOMP_DIR}/src/kernel)
target_link_libraries(wrath_runtime_regression PRIVATE xboxrecomp)

add_executable(wrath_fifo_regression EXCLUDE_FROM_ALL
    tests/fifo_regression.c ${XBOXRECOMP_DIR}/src/kernel/nv2a_pb_scan.c)

add_executable(wrath_render_regression EXCLUDE_FROM_ALL
    tests/render_regression.c ${XBOXRECOMP_DIR}/src/kernel/nv2a_combiner.c)
target_include_directories(wrath_render_regression PRIVATE ${XBOXRECOMP_DIR}/src/kernel)

add_executable(wrath_memory_regression EXCLUDE_FROM_ALL
    ${XBOXRECOMP_DIR}/tests/memory_regressions/test_main.c)
target_include_directories(wrath_memory_regression PRIVATE ${XBOXRECOMP_DIR}/src/kernel)
target_link_libraries(wrath_memory_regression PRIVATE xboxrecomp)

add_executable(wrath_hardware_regression EXCLUDE_FROM_ALL
    tests/hardware_regression.c ${XBOXRECOMP_DIR}/src/kernel/nv2a_hw.c
    ${XBOXRECOMP_DIR}/src/kernel/nv2a_combiner.c
    ${XBOXRECOMP_DIR}/src/kernel/nv2a_vsh_interp.c)
target_include_directories(wrath_hardware_regression PRIVATE ${XBOXRECOMP_DIR}/src/kernel)
target_link_libraries(wrath_hardware_regression PRIVATE d3d11 dxgi dxguid d3dcompiler)
add_executable(wrath_profile_runtime EXCLUDE_FROM_ALL tools/profile_runtime.c)
target_link_libraries(wrath_profile_runtime PRIVATE dbghelp)
add_executable(wrath_pc_controls_regression EXCLUDE_FROM_ALL tests/pc_controls_regression.c)
target_include_directories(wrath_pc_controls_regression PRIVATE ${XBOXRECOMP_DIR}/src/input)
target_link_libraries(wrath_pc_controls_regression PRIVATE xboxrecomp)

add_executable(wrath_sony_controller_regression EXCLUDE_FROM_ALL
    tests/sony_controller_regression.c ${XBOXRECOMP_DIR}/src/input/sony_gamepad.c)
target_include_directories(wrath_sony_controller_regression PRIVATE ${XBOXRECOMP_DIR}/src/input ${XBOXRECOMP_DIR}/src ${XBOXRECOMP_DIR}/include)
target_link_libraries(wrath_sony_controller_regression PRIVATE xinput)

# Include paths for generated recomp headers
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp
    ${XBOXRECOMP_DIR}/include
)

# Windows SDK libraries needed at link time
target_link_libraries(${PROJECT_NAME} PRIVATE
    d3d11
    dxgi
    dxguid
    xinput
    winmm
    # Lets the fault handler resolve the host RIP back to the generated
    # function's symbol, i.e. to the guest function that faulted.
    dbghelp
)

# MSVC-specific: large address aware, increase section limit for big generated files
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        /LARGEADDRESSAWARE
    )
    # The generated code files can be very large. Increase object file section limit.
    target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
endif()

# â”€â”€ Game-specific additions â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
#
# Add any game-specific libraries, loaders, or custom renderers below.
# Examples:
#
# # Custom texture loader for your game's format
# target_sources(${PROJECT_NAME} PRIVATE src/texture_loader.c)
#
# # If your game uses RenderWare, you may need a RW bridge layer
# target_sources(${PROJECT_NAME} PRIVATE src/rw_bridge.c)
#
# # Additional compile definitions for debugging
# target_compile_definitions(${PROJECT_NAME} PRIVATE
#     ENABLE_ICALL_TRACE=1
#     VERBOSE_KERNEL_LOG=1
# )


add_executable(wrath_sound_queue_regression EXCLUDE_FROM_ALL tests/sound_queue_regression.c)

add_executable(wrath_gpu_notify_regression EXCLUDE_FROM_ALL tests/gpu_notify_regression.c)
target_include_directories(wrath_gpu_notify_regression PRIVATE ${XBOXRECOMP_DIR}/src/kernel)
target_link_libraries(wrath_gpu_notify_regression PRIVATE xboxrecomp)

add_executable(wrath_online_save_format EXCLUDE_FROM_ALL tests/online_save_format.c)
add_executable(wrath_online_save_finish EXCLUDE_FROM_ALL tests/online_save_finish.c)

add_executable(wrath_discord_endpoint EXCLUDE_FROM_ALL tests/discord_endpoint.c src/pc_discord.c)

add_executable(wrath_sound_voice_regression EXCLUDE_FROM_ALL tests/sound_voice_regression.c)

add_executable(wrath_online_ports_regression EXCLUDE_FROM_ALL tests/online_ports_regression.c src/pc_steam_ipc.c)
target_link_libraries(wrath_online_ports_regression PRIVATE ws2_32)

add_executable(wrath_board_sound_regression EXCLUDE_FROM_ALL tests/board_sound_regression.c)

add_executable(wrath_snapshot_codec_regression EXCLUDE_FROM_ALL tests/snapshot_codec_regression.c)
