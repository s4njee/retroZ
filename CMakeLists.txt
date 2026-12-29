cmake_minimum_required(VERSION 3.25)

project(retroZ
    VERSION 0.1.0
    DESCRIPTION "A ZSNES-styled libretro frontend"
    LANGUAGES C CXX)

if(RETROZ_WINDOWS_ARM64 AND NOT (WIN32 AND MSVC AND
        CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64"))
    message(FATAL_ERROR "The Windows ARM64 preset requires an ARM64 MSVC developer shell.")
endif()

set(RETROZ_RELEASE_TAG "" CACHE STRING "Release tag for the displayed version, for example v0.1.0-rc.1")
set(RETROZ_DISPLAY_VERSION "${PROJECT_VERSION}")
set(RETROZ_WINDOWS_VERSION_FLAGS 0)
if(NOT RETROZ_RELEASE_TAG STREQUAL "")
    if(NOT RETROZ_RELEASE_TAG MATCHES "^v([0-9]+\\.[0-9]+\\.[0-9]+)(-rc\\.[0-9]+)?$")
        message(FATAL_ERROR "RETROZ_RELEASE_TAG must be vX.Y.Z or vX.Y.Z-rc.N.")
    endif()
    if(NOT "${CMAKE_MATCH_1}" STREQUAL "${PROJECT_VERSION}")
        message(FATAL_ERROR "Release tag ${RETROZ_RELEASE_TAG} must match project version ${PROJECT_VERSION}.")
    endif()
    string(SUBSTRING "${RETROZ_RELEASE_TAG}" 1 -1 RETROZ_DISPLAY_VERSION)
    if(NOT "${CMAKE_MATCH_2}" STREQUAL "")
        set(RETROZ_WINDOWS_VERSION_FLAGS VS_FF_PRERELEASE)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    # 13.3 is the first macOS whose libc++ ships std::format's floating-point support.
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Minimum macOS version" FORCE)
endif()

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
endif()

option(RETROZ_BUILD_TESTS "Build the unit test suite" ON)
option(RETROZ_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(RETROZ_SANITIZE "Build with AddressSanitizer and UBSan (GCC/Clang only)" OFF)
option(RETROZ_FUZZ "Build the libFuzzer targets in fuzz/ (Clang only)" OFF)
option(RETROZ_STATIC_RUNTIME
    "Link libstdc++ and libgcc statically (Linux), so the binary runs on older distributions" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(Dependencies)
include(VideoShaders)
include(Fonts)

if(RETROZ_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "RETROZ_SANITIZE is only supported with GCC/Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

if(RETROZ_STATIC_RUNTIME)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        message(FATAL_ERROR "RETROZ_STATIC_RUNTIME is only supported with GCC on Linux")
    endif()
    add_link_options(-static-libstdc++ -static-libgcc)
endif()

configure_file(src/app/Version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/app/Version.h" @ONLY)
retroz_embed_video_shaders("${CMAKE_CURRENT_BINARY_DIR}/generated/video/Embedded.h")
retroz_embed_fonts("${CMAKE_CURRENT_BINARY_DIR}/generated/gui/EmbeddedFonts.cpp")

# stb_truetype, for the GUI themes' text. Its implementation is a C file of its own, built
# without retroZ's warnings.
add_library(retroz_stb STATIC src/gui/StbTruetype.c src/library/ui/StbImage.c)
target_include_directories(retroz_stb PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(retroz_stb SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
if(UNIX)
    target_link_libraries(retroz_stb PUBLIC m)
endif()

# ZSNES uses snes_ntsc 0.2.2. The C code makes the kernels the GLSL filter samples.
add_library(retroz_ntsc STATIC third_party/snes-ntsc/snes_ntsc.c)
target_include_directories(retroz_ntsc SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/snes-ntsc")
if(UNIX)
    target_link_libraries(retroz_ntsc PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# retroz_lib: everything except main(), shared by the executable and the tests.
# ---------------------------------------------------------------------------
add_library(retroz_lib STATIC
    src/app/App.cpp
    src/app/CommandLine.cpp
    src/app/GameOpen.cpp
    src/app/InGame.cpp
    src/app/LibraryScreen.cpp
    src/app/Lifecycle.cpp
    src/audio/AudioOutput.cpp
    src/audio/MicrophoneCapture.cpp
    src/config/Ini.cpp
    src/config/Settings.cpp
    src/emu/Archive.cpp
    src/emu/CheatCodes.cpp
    src/emu/CheatMemory.cpp
    src/emu/DolphinCheats.cpp
    src/emu/Cheats.cpp
    src/emu/Content.cpp
    src/emu/ContentInfo.cpp
    src/emu/Controllers.cpp
    src/emu/CoreAssets.cpp
    src/emu/CoreCatalog.cpp
    src/emu/Microphone.cpp
    src/emu/Patch.cpp
    src/emu/Rewind.cpp
    src/emu/Rollback.cpp
    src/emu/SaveState.cpp
    src/emu/Snapshot.cpp
    src/emu/Movie.cpp
    src/emu/Netplay.cpp
    src/emu/Session.cpp
    src/emu/Sram.cpp
    src/emu/StateSlots.cpp
    src/emu/Subsystem.cpp
    src/emu/Vfs.cpp
    src/gui/Background.cpp
    src/gui/Canvas.cpp
    src/gui/DisplayList.cpp
    src/gui/Effects.cpp
    src/gui/Font.cpp
    src/gui/Gui.cpp
    src/gui/LabelCase.cpp
    src/gui/Menu.cpp
    src/gui/Osd.cpp
    src/gui/Palette.cpp
    src/gui/Raster.cpp
    src/gui/RasterTheme.cpp
    src/gui/Snow.cpp
    src/gui/Themes.cpp
    src/gui/Utf8.cpp
    src/gui/Window.cpp
    src/gui/ZsnesTheme.cpp
    src/gui/screens/CheatScreens.cpp
    src/gui/screens/ConfigScreens.cpp
    src/gui/screens/CoresScreen.cpp
    src/gui/screens/FileList.cpp
    src/gui/screens/DevicesScreen.cpp
    src/gui/screens/InputScreen.cpp
    src/gui/screens/LoadScreen.cpp
    src/gui/screens/MovieScreen.cpp
    src/gui/screens/NetplayScreen.cpp
    src/gui/screens/Screens.cpp
    src/gui/screens/SimpleScreens.cpp
    src/gui/screens/StateScreens.cpp
    src/gui/themes/BlackbirdTheme.cpp
    src/gui/screens/VideoScreen.cpp
    src/gui/screens/VideoShaderTab.cpp
    src/input/Binding.cpp
    src/input/Hotkeys.cpp
    src/input/InputManager.cpp
    src/library/GameList.cpp
    src/library/History.cpp
    src/library/Library.cpp
    src/library/Media.cpp
    src/library/Names.cpp
    src/library/Scan.cpp
    src/library/Scraper.cpp
    src/library/Shelf.cpp
    src/library/Videos.cpp
    src/library/ui/Consoles.cpp
    src/library/ui/Icons.cpp
    src/library/ui/Pen.cpp
    src/library/ui/Pictures.cpp
    src/library/ui/View.cpp
    src/library/ui/ViewDraw.cpp
    src/libretro/CoreHost.cpp
    src/libretro/CoreOptions.cpp
    src/platform/CrashReport.cpp
    src/platform/ExternalLauncher.cpp
    src/platform/Https.cpp
    src/platform/Signatures.cpp
    src/platform/UdpPeer.cpp
    src/platform/Platform.cpp
    src/platform/PowerEvents.cpp
    src/platform/Program.cpp
    src/platform/SharedSurface.cpp
    src/systems/Bios.cpp
    src/systems/DiscImage.cpp
    src/systems/Systems.cpp
    src/systems/VideoOptions.cpp
    src/util/File.cpp
    src/util/Log.cpp
    src/util/Md5.cpp
    src/util/Png.cpp
    src/video/Filters.cpp
    src/video/AviWriter.cpp
    src/video/Frame.cpp
    src/video/GlProgram.cpp
    src/video/HwRenderer.cpp
    src/video/PlanarPresenter.cpp
    src/video/Presenter.cpp
    src/video/ShaderPreset.cpp
    src/video/Viewport.cpp
    src/video/VulkanCore.cpp
    src/video/VulkanPost.cpp
    src/video/VulkanPresenter.cpp
)
target_include_directories(retroz_lib PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(retroz_lib PUBLIC SDL3::SDL3 retroz::glad retroz::libretro retroz::miniz
    retroz::chdr retroz::7z retroz::pugixml)
target_include_directories(retroz_lib SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/librashader"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan-headers/include")
target_link_libraries(retroz_lib PRIVATE retroz_ntsc)
if(WIN32)
    target_link_libraries(retroz_lib PRIVATE comctl32 d3d11 dxgi)
endif()
if(APPLE)
    target_sources(retroz_lib PRIVATE src/platform/HttpsMac.mm)
    set_source_files_properties(src/platform/HttpsMac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(retroz_lib PRIVATE "-framework Foundation" "-framework Security")
elseif(WIN32)
    target_sources(retroz_lib PRIVATE src/platform/HttpsWin.cpp)
    target_link_libraries(retroz_lib PRIVATE winhttp bcrypt crypt32 ws2_32)
else()
    find_package(CURL 7.66 REQUIRED)
    target_sources(retroz_lib PRIVATE src/platform/HttpsCurl.cpp)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(retroz_lib PRIVATE CURL::libcurl OpenSSL::Crypto)
endif()
if(APPLE)
    target_link_libraries(retroz_lib PRIVATE objc) # Platform.cpp asks AppKit about motion
    # SharedSurface.cpp passes pictures from Vulkan to OpenGL
    target_link_libraries(retroz_lib PRIVATE "-framework CoreFoundation" "-framework IOSurface"
        "-framework OpenGL")
endif()
target_link_libraries(retroz_lib PUBLIC retroz_stb)
target_sources(retroz_lib PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/gui/EmbeddedFonts.cpp")
set(RETROZ_CORE_CATALOG_KEY "" CACHE FILEPATH "Trusted DER public key of the release core list")
set(RETROZ_CORE_CATALOG_KEY_BYTES "")
if(RETROZ_CORE_CATALOG_KEY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${RETROZ_CORE_CATALOG_KEY}")
    file(READ "${RETROZ_CORE_CATALOG_KEY}" catalog_key_hex HEX LIMIT 4096)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "\\\\x\\1" RETROZ_CORE_CATALOG_KEY_BYTES "${catalog_key_hex}")
endif()
configure_file(cmake/CoreCatalogKey.h.in generated/CoreCatalogKey.h @ONLY)
# The themes' pixels must not depend on whether the compiler fuses multiply-adds (ARM does by
# default), so their golden images match on every platform. MSVC doesn't contract by default.
if(NOT MSVC)
    set_source_files_properties(src/gui/Raster.cpp src/gui/Font.cpp src/gui/StbTruetype.c
        src/gui/RasterTheme.cpp src/gui/themes/BlackbirdTheme.cpp
        src/library/ui/Icons.cpp src/library/ui/Pen.cpp src/library/ui/View.cpp
        src/library/ui/ViewDraw.cpp
        PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
retroz_set_warnings(retroz_lib)
# The Dolphin commit this checkout pins, so retroZ can warn about a core installed from another
# (src/emu/CoreAssets.h).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/cores/dolphin/dolphin.lock.json" RETROZ_DOLPHIN_LOCK)
string(JSON RETROZ_DOLPHIN_COMMIT GET "${RETROZ_DOLPHIN_LOCK}" commit)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/cores/dolphin/dolphin.lock.json")
set_source_files_properties(src/emu/CoreAssets.cpp PROPERTIES COMPILE_DEFINITIONS
                            "RETROZ_DOLPHIN_COMMIT=\"${RETROZ_DOLPHIN_COMMIT}\"")

# ---------------------------------------------------------------------------
# retroz: the application.
# ---------------------------------------------------------------------------
add_executable(retroz src/main.cpp)
if(WIN32)
    configure_file(cmake/WindowsVersion.rc.in
        "${CMAKE_CURRENT_BINARY_DIR}/generated/WindowsVersion.rc" @ONLY)
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/generated/WindowsVersion.rc"
        PROPERTIES OBJECT_DEPENDS
        "${PROJECT_SOURCE_DIR}/assets/retroz.ico;${PROJECT_SOURCE_DIR}/cmake/Windows.manifest")
    target_sources(retroz PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/WindowsVersion.rc")
    add_executable(retroz_launcher WIN32 src/platform/WindowsLauncher.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/generated/WindowsVersion.rc")
    set_target_properties(retroz_launcher PROPERTIES OUTPUT_NAME "retroZ Launcher")
    retroz_set_warnings(retroz_launcher)
    if(MSVC)
        target_link_options(retroz PRIVATE /MANIFEST:NO)
        target_link_options(retroz_launcher PRIVATE /MANIFEST:NO)
    endif()
endif()
file(GLOB_RECURSE RETROZ_SHADER_ASSETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/presets/*")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shader-assets.stamp"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/shaders/presets"
            "${CMAKE_CURRENT_BINARY_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_CURRENT_BINARY_DIR}/shader-assets.stamp"
    DEPENDS ${RETROZ_SHADER_ASSETS} VERBATIM)
add_custom_target(retroz_shader_assets DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/shader-assets.stamp")
add_dependencies(retroz retroz_shader_assets)
target_link_libraries(retroz PRIVATE retroz_lib)
retroz_set_warnings(retroz)
if(APPLE)
    # Cemu's core looks for MoltenVK and libusb in the program's own search path. The folders are
    # those of platform::vulkanLibraries(), in its order: both must get the same MoltenVK.
    target_link_options(retroz PRIVATE -Wl,-rpath,@executable_path/../Frameworks
                        -Wl,-rpath,/opt/homebrew/lib -Wl,-rpath,/usr/local/lib)
endif()

if(TARGET SDL3::SDL3-shared AND WIN32)
    # Put SDL3.dll next to retroz.exe so it runs straight from the build tree.
    add_custom_command(TARGET retroz POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:SDL3::SDL3-shared> $<TARGET_FILE_DIR:retroz>)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(RETROZ_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(RETROZ_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "RETROZ_FUZZ needs Clang (libFuzzer)")
    endif()
    add_subdirectory(fuzz)
endif()
