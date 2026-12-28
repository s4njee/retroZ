// Comparing file names that came from another computer: a game list may spell a name in another
// case than the disk does, and "é" as one character or as "e" with an accent after it.
#pragma once

#include <string>
#include <string_view>

namespace retroz::library {

// The same for every spelling of a UTF-8 name. Only for comparing: accents on Latin letters are
// dropped. Backslashes become slashes. Bytes that aren't UTF-8 are kept.
std::string matchKey(std::string_view name);

} // namespace retroz::library
