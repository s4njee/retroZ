# Eden's pinned sirit calls std::abort() without including its header. Keep the fix
# scoped to sirit's C++ sources, rather than editing Eden's fetched dependencies.
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cstdlib>")
