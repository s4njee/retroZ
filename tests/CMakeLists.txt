add_executable(retroz_tests
    unit/main.cpp
    unit/test_command_line.cpp
    unit/test_log.cpp
    unit/test_platform.cpp
)
target_link_libraries(retroz_tests PRIVATE retroz_lib retroz::doctest)
retroz_set_warnings(retroz_tests)

add_test(NAME unit COMMAND retroz_tests)

# CLI smoke checks: these run the real executable but never open a window.
add_test(NAME cli_version COMMAND retroz --version)
set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "^retroZ ${PROJECT_VERSION}")
add_test(NAME cli_help COMMAND retroz --help)
set_tests_properties(cli_help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: retroz")
add_test(NAME cli_bad_option COMMAND retroz --no-such-option)
set_tests_properties(cli_bad_option PROPERTIES WILL_FAIL TRUE)
