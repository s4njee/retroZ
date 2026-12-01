#pragma once

#include <string_view>

namespace retroz::video {

// Both shader bodies omit the version directive; the current platform supplies it.
unsigned buildProgram(std::string_view label, const char* vertex, const char* fragment,
                      const char* fragmentPrelude = "");

} // namespace retroz::video
