# libFuzzer targets (RETROZ_FUZZ, Clang only). Each links only the code it fuzzes.
add_executable(retroz_fuzz_patch patch_fuzzer.cpp ${CMAKE_SOURCE_DIR}/src/emu/Patch.cpp)
target_include_directories(retroz_fuzz_patch PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(retroz_fuzz_patch PRIVATE retroz::miniz)
target_compile_options(retroz_fuzz_patch PRIVATE -fsanitize=fuzzer)
target_link_options(retroz_fuzz_patch PRIVATE -fsanitize=fuzzer)
retroz_set_warnings(retroz_fuzz_patch)

# libchdr again, built so that the fuzzer sees which of its code runs.
get_target_property(chdr_sources retroz_chdr SOURCES)
add_library(retroz_fuzz_chdr STATIC ${chdr_sources})
target_include_directories(retroz_fuzz_chdr SYSTEM PUBLIC
    $<TARGET_PROPERTY:retroz_chdr,INCLUDE_DIRECTORIES>)
target_compile_definitions(retroz_fuzz_chdr PRIVATE
    $<TARGET_PROPERTY:retroz_chdr,COMPILE_DEFINITIONS>)
target_compile_options(retroz_fuzz_chdr PRIVATE
    $<TARGET_PROPERTY:retroz_chdr,COMPILE_OPTIONS> -fsanitize=fuzzer-no-link)

add_executable(retroz_fuzz_disc disc_fuzzer.cpp
    ${CMAKE_SOURCE_DIR}/src/systems/DiscImage.cpp
    ${CMAKE_SOURCE_DIR}/src/platform/Platform.cpp
    ${CMAKE_SOURCE_DIR}/src/util/File.cpp)
target_include_directories(retroz_fuzz_disc PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(retroz_fuzz_disc PRIVATE retroz_fuzz_chdr SDL3::SDL3)
target_compile_options(retroz_fuzz_disc PRIVATE -fsanitize=fuzzer)
target_link_options(retroz_fuzz_disc PRIVATE -fsanitize=fuzzer)
retroz_set_warnings(retroz_fuzz_disc)
