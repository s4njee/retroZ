# Third-party dependencies.
#
#   SDL3     Uses an installed SDL3 (>= 3.2) if CMake can find one, otherwise downloads and
#            builds a pinned release statically. Set RETROZ_FETCH_SDL3=ON to always download.
#   glad     Vendored, generated GL 3.3 core loader (third_party/glad).
#   libretro Vendored API header (third_party/libretro).
#   miniz    Vendored zip reader (third_party/miniz).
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
