// libFuzzer target for the IPS, UPS and BPS parsers (emu/Patch.cpp), which read files from
// anywhere. Built with -DRETROZ_FUZZ=ON (Clang; the linux-asan preset turns it on):
//
//   build/linux-asan/fuzz/retroz_fuzz_patch -max_total_time=600 fuzz/corpus/patch
//
// Random bytes almost never pass UPS and BPS's checksums, so the harness repairs them first:
// the game is as long as the patch says the original is, the source CRC is set to that game's,
// and the patch's own CRC is recomputed. The parsing behind the checksums then gets exercised.
#include "emu/Patch.h"

#include <miniz.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

std::uint64_t number(const std::uint8_t* data, std::size_t size, std::size_t& pos) {
    std::uint64_t value = 0, shift = 1;
    for (int i = 0; i < 10 && pos < size; ++i) {
        const std::uint8_t x = data[pos++];
        value += (x & 0x7Fu) * shift;
        if (x & 0x80u) return value;
        shift <<= 7u;
        value += shift;
    }
    return 0;
}

void putLe32(std::uint8_t* at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) at[i] = static_cast<std::uint8_t>(v >> (8 * i));
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    std::vector<std::uint8_t> patch(data, data + size);
    std::vector<std::uint8_t> game(4096);
    for (std::size_t i = 0; i < game.size(); ++i) game[i] = static_cast<std::uint8_t>(i * 13);

    const bool checked =
        size >= 16 && (std::memcmp(data, "UPS1", 4) == 0 || std::memcmp(data, "BPS1", 4) == 0);
    if (checked) {
        std::size_t pos = 4;
        const std::uint64_t sourceSize = number(data, size, pos);
        if (sourceSize > (1u << 20)) return 0;
        game.resize(static_cast<std::size_t>(sourceSize));
        const auto crc = [](const std::uint8_t* p, std::size_t n) {
            return static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, p, n));
        };
        putLe32(patch.data() + size - 12, crc(game.data(), game.size()));
        putLe32(patch.data() + size - 4, crc(patch.data(), size - 4));
    }
    const auto before = game;
    const auto result = retroz::emu::applyPatch(patch, game);
    // A patch that isn't applied must leave the game exactly as it was.
    if (result.status != retroz::emu::PatchStatus::Applied && game != before) __builtin_trap();
    return 0;
}
