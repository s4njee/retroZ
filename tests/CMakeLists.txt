# --- Test cores --------------------------------------------------------------------------
# Built as real shared libraries so the tests exercise the same loading path as real cores.
foreach(core retroz_testcore retroz_keptcore retroz_dolphincore retroz_badcore retroz_glcore retroz_preferredcore
        retroz_vkcore retroz_vkcore1 retroz_testvideo)
    if(core STREQUAL "retroz_testcore")
        add_library(${core} MODULE testcore/testcore.c)
    elseif(core STREQUAL "retroz_keptcore")
        # Has the name of a core that must not be started twice.
        add_library(${core} MODULE testcore/testcore.c)
        target_compile_definitions(${core} PRIVATE TESTCORE_NAME="Cemu")
    elseif(core STREQUAL "retroz_dolphincore")
        # Has the name of the core that gets its cheats and states handled another way.
        add_library(${core} MODULE testcore/testcore.c)
        target_compile_definitions(${core} PRIVATE TESTCORE_NAME="dolphin-emu")
    elseif(core STREQUAL "retroz_glcore")
        add_library(${core} MODULE testcore/glcore.c)
    elseif(core STREQUAL "retroz_preferredcore")
        add_library(${core} MODULE testcore/glcore.c)
        target_compile_definitions(${core} PRIVATE RETROZ_PREFERRED)
    elseif(core STREQUAL "retroz_vkcore")
        add_library(${core} MODULE testcore/vkcore.c)
        target_include_directories(${core} SYSTEM PRIVATE
            "${PROJECT_SOURCE_DIR}/third_party/vulkan-headers/include")
    elseif(core STREQUAL "retroz_vkcore1")
        # The same with version 1 of the negotiation interface, as Cemu.
        add_library(${core} MODULE testcore/vkcore.c)
        target_compile_definitions(${core} PRIVATE RETROZ_NEGOTIATION_V1)
        target_include_directories(${core} SYSTEM PRIVATE
            "${PROJECT_SOURCE_DIR}/third_party/vulkan-headers/include")
    elseif(core STREQUAL "retroz_testvideo")
        # Stands in for retroz-video.
        add_library(${core} MODULE testvideo/testvideo.c)
        target_include_directories(${core} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    else()
        add_library(${core} MODULE testcore/badcore.c)
    endif()
    target_link_libraries(${core} PRIVATE retroz::libretro)
    set_target_properties(${core} PROPERTIES
        PREFIX ""
        C_STANDARD 99
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cores")
    if(APPLE)
        set_target_properties(${core} PROPERTIES SUFFIX ".dylib")
    endif()
endforeach()

# Stands in for Skyscraper.
add_executable(retroz_testskyscraper testskyscraper/testskyscraper.cpp)
target_link_libraries(retroz_testskyscraper PRIVATE retroz_lib)
retroz_set_warnings(retroz_testskyscraper)

# --- Unit and integration tests -----------------------------------------------------------
add_executable(retroz_tests
    unit/main.cpp
    unit/test_archive.cpp
    unit/test_bios.cpp
    unit/test_cheats.cpp
    unit/test_dolphin_cheats.cpp
    unit/test_command_line.cpp
    unit/test_content.cpp
    unit/test_controllers.cpp
    unit/test_core_assets.cpp
    unit/test_core_catalog.cpp
    unit/test_core_cheats.cpp
    unit/test_video_options.cpp
    unit/test_core_options.cpp
    unit/test_disc_image.cpp
    unit/test_eden.cpp
    unit/test_file.cpp
    unit/test_frame.cpp
    unit/test_game_open.cpp
    unit/test_gui.cpp
    unit/test_gui_blackbird.cpp
    unit/test_gui_canvas.cpp
    unit/test_gui_golden.cpp
    unit/test_gui_layout.cpp
    unit/test_gui_screens.cpp
    unit/test_gui_theme.cpp
    unit/test_history.cpp
    unit/test_https.cpp
    unit/test_config.cpp
    unit/test_file_list.cpp
    unit/test_gui_palette.cpp
    unit/test_gui_raster.cpp
    unit/test_ingame.cpp
    unit/test_input.cpp
    unit/test_library.cpp
    unit/test_library_view.cpp
    unit/test_library_golden.cpp
    unit/test_lifecycle.cpp
    unit/test_media.cpp
    unit/test_patch.cpp
    unit/test_log.cpp
    unit/test_microphone.cpp
    unit/test_movie.cpp
    unit/test_netplay.cpp
    unit/test_platform.cpp
    unit/test_png.cpp
    unit/test_rate_control.cpp
    unit/test_savestate.cpp
    unit/test_shelf.cpp
    unit/test_speed.cpp
    unit/test_scraper.cpp
    unit/test_services.cpp
    unit/test_session.cpp
    unit/test_shader_override.cpp
    unit/test_sram.cpp
    unit/test_systems.cpp
    unit/test_vfs.cpp
    unit/test_videos.cpp
    unit/test_viewport.cpp
)
target_link_libraries(retroz_tests PRIVATE retroz_lib retroz::doctest)
target_compile_definitions(retroz_tests PRIVATE
    RETROZ_TESTCORE_PATH="$<TARGET_FILE:retroz_testcore>"
    RETROZ_KEPTCORE_PATH="$<TARGET_FILE:retroz_keptcore>"
    RETROZ_DOLPHINCORE_PATH="$<TARGET_FILE:retroz_dolphincore>"
    RETROZ_BADCORE_PATH="$<TARGET_FILE:retroz_badcore>"
    RETROZ_TESTVIDEO_PATH="$<TARGET_FILE:retroz_testvideo>"
    RETROZ_TESTSKYSCRAPER_PATH="$<TARGET_FILE:retroz_testskyscraper>"
    RETROZ_TEST_CORE_CATALOG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/core-catalog"
    RETROZ_TEST_VIDEOS="${CMAKE_CURRENT_SOURCE_DIR}/data/video"
    RETROZ_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    RETROZ_GOLDEN_OUT="${CMAKE_CURRENT_BINARY_DIR}/golden-actual")
add_dependencies(retroz_tests retroz_testcore retroz_keptcore retroz_dolphincore retroz_badcore retroz_testvideo
    retroz_testskyscraper)
# The .chd files the tests make are packed with the encoder libchdr brings.
target_include_directories(retroz_tests SYSTEM PRIVATE
    "${CMAKE_SOURCE_DIR}/third_party/libchdr/deps/lzma/include")
retroz_set_warnings(retroz_tests)
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:retroz_tests>/fbneo-arcade.txt"
    CONTENT "retroz-arcade-fixture\n")

add_test(NAME unit COMMAND retroz_tests)

add_executable(retroz_netplay_session netplay_session.cpp)
target_link_libraries(retroz_netplay_session PRIVATE retroz_lib)
target_include_directories(retroz_netplay_session PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/unit")
target_compile_definitions(retroz_netplay_session PRIVATE RETROZ_TESTCORE_PATH="$<TARGET_FILE:retroz_testcore>")
add_dependencies(retroz_netplay_session retroz_testcore)
retroz_set_warnings(retroz_netplay_session)
add_test(NAME netplay_rollback COMMAND retroz_netplay_session match)
add_test(NAME netplay_mismatch COMMAND retroz_netplay_session mismatch)
set_tests_properties(netplay_rollback netplay_mismatch PROPERTIES TIMEOUT 25)


add_executable(retroz_gl_tests video_filters_gl.cpp hw_render_gl.cpp planar_presenter_gl.cpp
    shader_preset_gl.cpp dolphin_core_gl.cpp)
target_link_libraries(retroz_gl_tests PRIVATE retroz_lib retroz::doctest)
target_include_directories(retroz_gl_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/unit")
target_compile_definitions(retroz_gl_tests PRIVATE
    RETROZ_GLCORE_PATH="$<TARGET_FILE:retroz_glcore>"
    RETROZ_PREFERREDCORE_PATH="$<TARGET_FILE:retroz_preferredcore>"
    RETROZ_VKCORE_PATH="$<TARGET_FILE:retroz_vkcore>"
    RETROZ_VKCORE1_PATH="$<TARGET_FILE:retroz_vkcore1>"
    RETROZ_SLANG_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/slang"
    RETROZ_STARTER_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders/presets"
    RETROZ_TESTCORE_PATH="$<TARGET_FILE:retroz_testcore>")
add_dependencies(retroz_gl_tests retroz_glcore retroz_preferredcore retroz_vkcore retroz_vkcore1
    retroz_testcore)
retroz_set_warnings(retroz_gl_tests)
add_executable(retroz_vulkan_tests video_vulkan.cpp unit/test_gui_golden.cpp
    unit/test_library_golden.cpp)
target_link_libraries(retroz_vulkan_tests PRIVATE retroz_lib retroz::doctest)
target_include_directories(retroz_vulkan_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/unit")
target_compile_definitions(retroz_vulkan_tests PRIVATE RETROZ_VULKAN_GOLDENS
    RETROZ_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    RETROZ_GOLDEN_OUT="${CMAKE_CURRENT_BINARY_DIR}/golden-actual/vulkan"
    RETROZ_SLANG_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data/slang"
    RETROZ_STARTER_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders/presets")
retroz_set_warnings(retroz_vulkan_tests)
add_test(NAME video_vulkan COMMAND retroz_vulkan_tests)
set_tests_properties(video_vulkan PROPERTIES SKIP_RETURN_CODE 77)

add_test(NAME video_gl COMMAND retroz_gl_tests)
set_tests_properties(video_gl PROPERTIES SKIP_RETURN_CODE 77)
if(RETROZ_SANITIZE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # SDL's offscreen EGL context leaks a driver allocation even without a test case.
    # Use X11 for the sanitizer's GL test so leak detection stays enabled.
    set_tests_properties(video_gl PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=x11")
endif()
if(WIN32)
    set_tests_properties(video_gl PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:retroz>")
endif()

if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE OR WIN32) AND NOT RETROZ_SANITIZE)
    add_executable(retroz_eden_session eden_session.cpp)
    target_link_libraries(retroz_eden_session PRIVATE retroz_lib)
    target_include_directories(retroz_eden_session PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/unit")
    retroz_set_warnings(retroz_eden_session)
    add_test(NAME eden_session COMMAND retroz_eden_session $<TARGET_FILE:retroz_testcore>)
    add_test(NAME pcsx2_session COMMAND retroz_eden_session $<TARGET_FILE:retroz_testcore> ps2)
    add_test(NAME azahar_session COMMAND retroz_eden_session $<TARGET_FILE:retroz_testcore> 3ds)
    if(APPLE)
        set(EDEN_TEST_VIDEO cocoa)
    elseif(WIN32)
        set(EDEN_TEST_VIDEO windows)
        set_tests_properties(eden_session pcsx2_session azahar_session PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:retroz>")
    else()
        set(EDEN_TEST_VIDEO offscreen)
    endif()
    set_tests_properties(eden_session pcsx2_session azahar_session PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 25
        ENVIRONMENT "SDL_VIDEO_DRIVER=${EDEN_TEST_VIDEO};SDL_AUDIO_DRIVER=dummy")
endif()

if(NOT RETROZ_SANITIZE)
    # The library in the running app: starting, pausing, leaving and closing games.
    add_executable(retroz_library_session library_session.cpp)
    target_link_libraries(retroz_library_session PRIVATE retroz_lib)
    target_include_directories(retroz_library_session PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/unit")
    retroz_set_warnings(retroz_library_session)
    # The stand-in for retroz-video, where the app looks for the real one.
    add_dependencies(retroz_library_session retroz_testvideo retroz_testskyscraper)
    set(TESTVIDEO_NAME "libretroz-video.so")
    if(WIN32)
        set(TESTVIDEO_NAME "retroz-video.dll")
        set(LIBRARY_TEST_VIDEO windows)
    elseif(APPLE)
        set(TESTVIDEO_NAME "libretroz-video.dylib")
        set(LIBRARY_TEST_VIDEO cocoa)
    else()
        set(LIBRARY_TEST_VIDEO offscreen)
    endif()
    add_custom_command(TARGET retroz_library_session POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:retroz_testvideo>
            "$<TARGET_FILE_DIR:retroz_library_session>/${TESTVIDEO_NAME}")
    add_test(NAME library_session
        COMMAND retroz_library_session $<TARGET_FILE:retroz_testcore>
            $<TARGET_FILE:retroz_testskyscraper>)
    set_tests_properties(library_session PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60
        ENVIRONMENT "SDL_VIDEO_DRIVER=${LIBRARY_TEST_VIDEO};SDL_AUDIO_DRIVER=dummy")
    if(WIN32)
        add_test(NAME windows_session_recovery
            COMMAND retroz_library_session --windows-recovery $<TARGET_FILE:retroz_testcore>)
        set_tests_properties(windows_session_recovery PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60
            ENVIRONMENT "SDL_VIDEO_DRIVER=windows;SDL_AUDIO_DRIVER=disk")
        add_test(NAME windows_pointer
            COMMAND retroz_library_session --windows-pointer $<TARGET_FILE:retroz_testcore>)
        set_tests_properties(windows_pointer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60
            ENVIRONMENT "SDL_VIDEO_DRIVER=windows;SDL_AUDIO_DRIVER=dummy")
        set_tests_properties(library_session PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:retroz>")
    endif()
endif()

# The Blackbird theme's colors come from the design system's tokens through a generator; fail if
# the generated header no longer matches them.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME https_loopback COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/test-https.py" $<TARGET_FILE:retroz_tests>)
    set_tests_properties(https_loopback PROPERTIES TIMEOUT 25)
    add_test(NAME blackbird_tokens
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/gen-blackbird-tokens.py" --check)
    add_test(NAME xxplorer_tokens
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/gen-xxplorer-tokens.py" --check)
    # Dolphin's submodule, its lock and externals.txt agree (cores/dolphin/UPDATING.md). Skipped
    # outside a git checkout.
    add_test(NAME dolphin_lock
        COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/update-dolphin.py"
                --check --offline)
    set_tests_properties(dolphin_lock PROPERTIES SKIP_RETURN_CODE 77
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    if(WIN32)
        # CTest's child environment can drop empty GIT_CONFIG_VALUE_* entries on Windows.
        # The offline check only needs the checkout's own Git configuration.
        set_tests_properties(dolphin_lock PROPERTIES ENVIRONMENT_MODIFICATION
            "GIT_CONFIG_COUNT=unset:")
        add_test(NAME windows_cemu_install COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/windows_cemu_install.py")
    endif()
    add_test(NAME dolphin_nightly_installer COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/dolphin_nightly_installer.py"
        "${PROJECT_SOURCE_DIR}/tools/install-dolphin-nightly.py")
    set_tests_properties(dolphin_nightly_installer PROPERTIES TIMEOUT 120)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE OR WIN32)
        add_test(NAME cli_eden_dispatch COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/eden_dispatch.py" $<TARGET_FILE:retroz>
            $<TARGET_FILE:retroz_testcore>)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME eden_installer COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/eden_installer.py" "${PROJECT_SOURCE_DIR}/tools/install-eden.py")
        set_tests_properties(eden_installer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 45)
    endif()
endif()

# --- CLI checks (no window is ever opened) ------------------------------------------------
add_test(NAME cli_version COMMAND retroz --version)
string(REPLACE "." "\\." retroz_version_regex "${RETROZ_DISPLAY_VERSION}")
set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "^retroZ ${retroz_version_regex}[\r\n]*$")
add_test(NAME cli_help COMMAND retroz --help)
set_tests_properties(cli_help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: retroz")
add_test(NAME cli_bad_option COMMAND retroz --no-such-option)
set_tests_properties(cli_bad_option PROPERTIES WILL_FAIL TRUE)

add_test(NAME cli_headless_hash
    COMMAND retroz --headless --frames 120 --hash
            --core $<TARGET_FILE:retroz_testcore>
            --data-dir "${CMAKE_CURRENT_BINARY_DIR}/cli-home/hash"
            ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.rztest)
set_tests_properties(cli_headless_hash PROPERTIES
    PASS_REGULAR_EXPRESSION "frame-hash: [0-9a-f]+\naudio-hash: [0-9a-f]+\nframes: 120")
add_test(NAME cli_headless_missing_core
    COMMAND retroz --headless --frames 1 --core no-such-core.so
            --data-dir "${CMAKE_CURRENT_BINARY_DIR}/cli-home/missing-core"
            ${CMAKE_CURRENT_SOURCE_DIR}/data/sample.rztest)
set_tests_properties(cli_headless_missing_core PROPERTIES WILL_FAIL TRUE)

if(WIN32 AND MSVC AND MSVC_CXX_ARCHITECTURE_ID MATCHES "^(x64|ARM64)$" AND
        Python3_Interpreter_FOUND)
    add_library(retroz_crashcore MODULE testcore/testcore.c)
    target_compile_definitions(retroz_crashcore PRIVATE RETROZ_TEST_CRASH)
    target_link_libraries(retroz_crashcore PRIVATE retroz::libretro)
    set_target_properties(retroz_crashcore PROPERTIES PREFIX "" C_STANDARD 99
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cores")
    add_test(NAME windows_crash_report COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/windows_crash_report.py" "$<TARGET_FILE:retroz>"
        "$<TARGET_FILE:retroz_crashcore>" "${CMAKE_CURRENT_SOURCE_DIR}/data/sample.rztest"
        "${MSVC_CXX_ARCHITECTURE_ID}")
    set_tests_properties(windows_crash_report PROPERTIES TIMEOUT 30)
endif()
