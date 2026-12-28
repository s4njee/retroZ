# Third-party dependencies.
#
#   SDL3     Uses an installed SDL3 (>= 3.2) if CMake can find one, otherwise downloads and
#            builds a pinned release statically. Set RETROZ_FETCH_SDL3=ON to always download.
#   glad     Vendored, generated GL 3.3 core loader (third_party/glad).
#   libretro Vendored API header (third_party/libretro).
#   miniz    Vendored zip reader (third_party/miniz).
#   libchdr  Vendored .chd disc image reader and its decoders (third_party/libchdr).
#   lzma-sdk Vendored .7z archive reader (third_party/lzma-sdk).
#   pugixml  Vendored XML parser (third_party/pugixml).
#   doctest  Vendored single header (third_party/doctest), used by tests/ only.

include(FetchContent)

set(RETROZ_SDL3_TAG "release-3.4.20" CACHE STRING "SDL3 git tag used when downloading SDL3")
option(RETROZ_FETCH_SDL3 "Always download and build SDL3 instead of using an installed copy" OFF)

if(NOT RETROZ_FETCH_SDL3)
    find_package(SDL3 3.2 CONFIG QUIET)
endif()

if(SDL3_FOUND)
    message(STATUS "retroZ: using installed SDL3 ${SDL3_VERSION}")
else()
    message(STATUS "retroZ: downloading SDL3 ${RETROZ_SDL3_TAG}")
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        ${RETROZ_SDL3_TAG}
        GIT_SHALLOW    TRUE
        SYSTEM)
    FetchContent_MakeAvailable(SDL3)
endif()

# glad (generated, C)
add_library(retroz_glad STATIC "${PROJECT_SOURCE_DIR}/third_party/glad/src/gl.c")
target_include_directories(retroz_glad SYSTEM PUBLIC "${PROJECT_SOURCE_DIR}/third_party/glad/include")
set_target_properties(retroz_glad PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(retroz::glad ALIAS retroz_glad)

# libretro API header
add_library(retroz_libretro INTERFACE)
target_include_directories(retroz_libretro SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/libretro")
add_library(retroz::libretro ALIAS retroz_libretro)

# doctest
add_library(retroz_doctest INTERFACE)
target_include_directories(retroz_doctest SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/doctest")
add_library(retroz::doctest ALIAS retroz_doctest)

# miniz (zip archives, C)
add_library(retroz_miniz STATIC "${PROJECT_SOURCE_DIR}/third_party/miniz/miniz.c")
target_include_directories(retroz_miniz SYSTEM PUBLIC "${PROJECT_SOURCE_DIR}/third_party/miniz")
set_target_properties(retroz_miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(retroz::miniz ALIAS retroz_miniz)

# libchdr (.chd disc images, C), with the parts of LZMA SDK, zstd and zlib it reads them with
set(chdr "${PROJECT_SOURCE_DIR}/third_party/libchdr")
file(GLOB chdr_sources CONFIGURE_DEPENDS
    "${chdr}/src/*.c" "${chdr}/deps/lzma/src/*.c" "${chdr}/deps/zlib/*.c"
    "${chdr}/deps/zstd/lib/common/*.c" "${chdr}/deps/zstd/lib/decompress/*.c")
add_library(retroz_chdr STATIC ${chdr_sources})
target_include_directories(retroz_chdr SYSTEM PUBLIC "${chdr}/include")
target_include_directories(retroz_chdr SYSTEM PRIVATE
    "${chdr}/deps/lzma/include" "${chdr}/deps/zlib" "${chdr}/deps/zstd/lib")
# One thread is enough, and zstd's assembly isn't vendored.
target_compile_definitions(retroz_chdr PRIVATE Z7_ST ZSTD_DISABLE_ASM=1)
if(MSVC)
    target_compile_definitions(retroz_chdr PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(RETROZ_SANITIZE)
    # Vendored C whose shifts and function pointer casts UBSan reports. AddressSanitizer, which
    # finds what a damaged image could do, stays on.
    target_compile_options(retroz_chdr PRIVATE -fno-sanitize=undefined)
endif()
set_target_properties(retroz_chdr PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(retroz::chdr ALIAS retroz_chdr)

# LZMA SDK's .7z archive reader (C). It takes LzmaDec.c and CpuArch.c from libchdr's copy of the
# SDK: LzmaDec.c is the same file in both versions, and of CpuArch.c it only asks what the
# processor can do.
file(GLOB sevenzip_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/third_party/lzma-sdk/*.c")
add_library(retroz_7z STATIC ${sevenzip_sources})
target_include_directories(retroz_7z SYSTEM PUBLIC "${PROJECT_SOURCE_DIR}/third_party/lzma-sdk")
target_link_libraries(retroz_7z PRIVATE retroz_chdr)
target_compile_definitions(retroz_7z PRIVATE Z7_ST)
if(RETROZ_SANITIZE)
    # As for libchdr: AddressSanitizer stays on.
    target_compile_options(retroz_7z PRIVATE -fno-sanitize=undefined)
endif()
set_target_properties(retroz_7z PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(retroz::7z ALIAS retroz_7z)

# pugixml (XML parser, C++), for the game lists Skyscraper writes
add_library(retroz_pugixml STATIC "${PROJECT_SOURCE_DIR}/third_party/pugixml/pugixml.cpp")
target_include_directories(retroz_pugixml SYSTEM PUBLIC "${PROJECT_SOURCE_DIR}/third_party/pugixml")
target_compile_definitions(retroz_pugixml PUBLIC PUGIXML_NO_XPATH)
set_target_properties(retroz_pugixml PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(retroz::pugixml ALIAS retroz_pugixml)
