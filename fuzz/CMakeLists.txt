# libFuzzer targets (RETROZ_FUZZ, Clang only). Each links only the code it fuzzes.
add_executable(retroz_fuzz_patch patch_fuzzer.cpp ${CMAKE_SOURCE_DIR}/src/emu/Patch.cpp)
target_include_directories(retroz_fuzz_patch PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(retroz_fuzz_patch PRIVATE retroz::miniz)
target_compile_options(retroz_fuzz_patch PRIVATE -fsanitize=fuzzer)
target_link_options(retroz_fuzz_patch PRIVATE -fsanitize=fuzzer)
retroz_set_warnings(retroz_fuzz_patch)
