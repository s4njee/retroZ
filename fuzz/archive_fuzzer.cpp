// libFuzzer target for the archive readers (emu/Archive.cpp, with miniz and the LZMA SDK behind
// it), which read files from anywhere. Built with -DRETROZ_FUZZ=ON (Clang; the linux-asan preset
// turns it on):
//
//   build/linux-asan/fuzz/retroz_fuzz_archive -max_total_time=600 fuzz/corpus/archive
//
// The seeds are small .zip and .7z files, one for each way of packing that retroZ reads and some
// that it doesn't.
#include "emu/Archive.h"
#include "systems/Systems.h"

#include <7zCrc.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

using retroz::emu::Archive;

namespace {

std::uint64_t little(const std::vector<std::uint8_t>& bytes, std::size_t at, int count) {
    std::uint64_t value = 0;
    for (int i = count - 1; i >= 0; --i)
        value = value << 8 | bytes[at + static_cast<std::size_t>(i)];
    return value;
}

void putCrc(std::vector<std::uint8_t>& bytes, std::size_t at, std::size_t from, std::size_t size) {
    const std::uint32_t crc = CrcCalc(bytes.data() + from, size);
    for (int i = 0; i < 4; ++i)
        bytes[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(crc >> (8 * i));
}

// A changed header fails its checksum, and nothing behind it would be tried: put it right.
void repairChecksums(std::vector<std::uint8_t>& bytes) {
    constexpr std::size_t kStart = 32;
    if (bytes.size() < kStart) return;
    const std::uint64_t room = bytes.size() - kStart;
    const auto offset = little(bytes, 12, 8), size = little(bytes, 20, 8);
    if (offset <= room && size <= room - offset)
        putCrc(bytes, 28, kStart + static_cast<std::size_t>(offset),
               static_cast<std::size_t>(size));
    putCrc(bytes, 8, 12, 20);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    static const bool tables = (CrcGenerateTable(), true);
    static_cast<void>(tables);
    constexpr std::size_t kLimit = 4 << 20;

    std::vector<std::uint8_t> bytes(data, data + size);
    const bool sevenZip = size > 0 && data[0] == '7';
    if (sevenZip) repairChecksums(bytes);
    auto problem = Archive::Problem::None;
    const auto archive = Archive::open(std::move(bytes), sevenZip ? "7z" : "zip", problem, kLimit);
    if (!archive != (problem != Archive::Problem::None)) __builtin_trap();
    if (!archive) return 0;
    for (unsigned i = 0; i < std::min(archive->count(), 32u); ++i) {
        const auto name = archive->name(i);
        if (name && name->empty()) __builtin_trap();
        if (!archive->supported(i)) continue;
        const auto header = archive->header(i);
        const auto file = archive->extract(i);
        if (!file.has_value() != (archive->problem() != Archive::Problem::None)) __builtin_trap();
        if (!file) continue;
        if (file->size() > kLimit) __builtin_trap();
        // The start of a file is the file's start, however it was read.
        if (header.size() != std::min(file->size(), retroz::systems::kHeaderBytes) ||
            !std::equal(header.begin(), header.end(), file->begin()))
            __builtin_trap();
    }
    return 0;
}
