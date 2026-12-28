// libFuzzer target for the game list reader (library/GameList.cpp, with pugixml behind it), which
// reads files other programs wrote. Built with -DRETROZ_FUZZ=ON (Clang; the linux-asan preset turns
// it on):
//
//   build/linux-asan/fuzz/retroz_fuzz_gamelist -max_total_time=600 fuzz/corpus/gamelist
#include "library/GameList.h"
#include "library/Names.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const auto list = retroz::library::parseGameList({reinterpret_cast<const char*>(data), size});
    for (const auto& game : list.games) {
        if (game.path.empty()) std::abort();
        if (!(game.details.rating >= 0 && game.details.rating <= 1)) std::abort();
        // Case must never tell two names apart, whatever bytes are around the letters.
        std::string upper = game.path;
        for (char& c : upper) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        if (retroz::library::matchKey(upper) != retroz::library::matchKey(game.path)) std::abort();
    }
    return 0;
}
