// libFuzzer target for the disc image readers (systems/DiscImage.cpp, with libchdr behind it),
// which read files from anywhere. Built with -DRETROZ_FUZZ=ON (Clang; the linux-asan preset
// turns it on):
//
//   build/linux-asan/fuzz/retroz_fuzz_disc -max_total_time=600 fuzz/corpus/disc
//
// The seeds are small discs in each of the ways chdman packs them, and a cue sheet. A .chd's
// packed sectors have a checksum, but it is checked after unpacking, so the decoders see
// whatever the fuzzer changes.
#include "systems/DiscImage.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>

namespace systems = retroz::systems;

namespace {

class MemorySource final : public systems::ByteSource {
public:
    explicit MemorySource(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    std::uint64_t size() const override { return bytes_.size(); }
    std::size_t read(std::uint64_t offset, std::span<std::uint8_t> out) override {
        if (offset >= bytes_.size()) return 0;
        const auto from = bytes_.subspan(static_cast<std::size_t>(offset));
        const auto count = std::min(from.size(), out.size());
        std::ranges::copy(from.first(count), out.begin());
        return count;
    }

private:
    std::span<const std::uint8_t> bytes_;
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 8 || std::memcmp(data, "MComprHD", 8) != 0) {
        const auto track =
            systems::firstDataTrack(std::string_view(reinterpret_cast<const char*>(data), size));
        // What it finds must be a layout the reader can use.
        if (track && (track->sectorBytes < systems::kDiscSector + track->dataOffset ||
                      track->sectorBytes > 2352))
            __builtin_trap();
        return 0;
    }
    if (const auto track =
            systems::openChd(std::make_unique<MemorySource>(std::span(data, size)))) {
        std::array<std::uint8_t, systems::kDiscSector> sector;
        for (const std::uint32_t i : {0u, 4u, 16u, 17u, 50u, 0xFFFFFFFFu}) track->read(i, sector);
    }
    return 0;
}
