# The pinned libretro CMake build encounters the Windows min/max macros in BlockDevices.cpp.
add_compile_definitions(NOMINMAX=)
# Match the name in the bundled FFmpeg library directives when ignoring its static CRT.
add_link_options(/NODEFAULTLIB:LIBCMT)
