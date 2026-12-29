cmake_minimum_required(VERSION 3.25)
project(retroz_mesen LANGUAGES C CXX)

# Use the translation units selected by Mesen's Libretro build.
file(READ "${MESEN_SOURCE}/Libretro/Makefile.common" mesen_makefile)
string(REPLACE "$(LIBRETRO_DIR)" "Libretro" mesen_makefile "${mesen_makefile}")
string(REPLACE "$(CORE_DIR)" "Core" mesen_makefile "${mesen_makefile}")
string(REPLACE "$(UTIL_DIR)" "Utilities" mesen_makefile "${mesen_makefile}")
string(REPLACE "$(SEVENZIP_DIR)" "SevenZip" mesen_makefile "${mesen_makefile}")
string(REGEX MATCHALL "(Libretro|Core|Utilities|SevenZip)/[A-Za-z0-9_./-]+\\.(cpp|c)"
       mesen_sources "${mesen_makefile}")
if(NOT mesen_sources)
    message(FATAL_ERROR "Mesen's Libretro source list is empty")
endif()
list(TRANSFORM mesen_sources PREPEND "${MESEN_SOURCE}/")

add_library(mesen_libretro SHARED ${mesen_sources})
set_target_properties(mesen_libretro PROPERTIES PREFIX "" CXX_STANDARD 14 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(mesen_libretro PRIVATE LIBRETRO WIN32 _UNICODE UNICODE)
target_compile_options(mesen_libretro PRIVATE -O2 "-ffile-prefix-map=${MESEN_SOURCE}=.")
target_link_options(mesen_libretro PRIVATE -static -Wl,--no-insert-timestamp -s)
target_link_libraries(mesen_libretro PRIVATE winmm shlwapi)
# The pinned source uses system_clock through a transitive include on older compilers.
set_source_files_properties("${MESEN_SOURCE}/Utilities/AutoResetEvent.cpp"
                            PROPERTIES COMPILE_OPTIONS "-include;chrono")
