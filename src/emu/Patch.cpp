#include "emu/Patch.h"

#include <miniz.h>

#include <algorithm>
#include <format>
#include <limits>

namespace retroz::emu {
namespace {

using Bytes = std::span<const std::uint8_t>;

std::uint32_t crc32(Bytes bytes) {
    return static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes.data(), bytes.size()));
}

std::uint32_t readLe32(Bytes bytes, std::size_t at) {
    return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8u |
           std::uint32_t{bytes[at + 2]} << 16u | std::uint32_t{bytes[at + 3]} << 24u;
}

// A bounds-checked reader over a patch; any read past `end` sets `failed`.
struct Reader {
    Bytes bytes;
    std::size_t pos = 0;
    std::size_t end = 0;
    bool failed = false;

    std::uint8_t byte() {
        if (pos >= end) {
            failed = true;
            return 0;
        }
        return bytes[pos++];
    }
    std::uint32_t be(int count) {
        std::uint32_t v = 0;
        for (int i = 0; i < count; ++i) v = v << 8u | byte();
        return v;
    }
    // beat's variable-length number (UPS, BPS): 7 bits a byte, the last one with bit 7 set,
    // each continuation adding one more of the next unit.
    std::uint64_t number() {
        std::uint64_t value = 0, shift = 1;
        for (int i = 0; i < 10; ++i) {
            const std::uint8_t x = byte();
            if (failed) return 0;
            value += (x & 0x7Fu) * shift;
            if (x & 0x80u) return value;
            shift <<= 7u;
            value += shift;
        }
        failed = true; // longer than any 64-bit number
        return 0;
    }
};

PatchResult damaged(std::string why) { return {PatchStatus::Damaged, std::move(why)}; }

PatchResult applyIps(Bytes patch, std::vector<std::uint8_t>& game) {
    Reader r{patch, 5, patch.size()};
    std::vector<std::uint8_t> out = game;
    for (;;) {
        if (r.end - r.pos >= 3 && patch[r.pos] == 'E' && patch[r.pos + 1] == 'O' &&
            patch[r.pos + 2] == 'F') {
            r.pos += 3;
            // Lunar IPS: three more bytes give the size to cut the game to.
            if (r.end - r.pos == 3) {
                const std::size_t size = r.be(3);
                if (size < out.size()) out.resize(size);
            }
            game = std::move(out);
            return {PatchStatus::Applied, {}};
        }
        const std::size_t offset = r.be(3);
        std::size_t length = r.be(2);
        const bool run = length == 0;
        std::uint8_t fill = 0;
        if (run) {
            length = r.be(2);
            fill = r.byte();
        }
        if (r.failed) return damaged("the IPS patch ends without EOF");
        if (!run && r.end - r.pos < length) return damaged("an IPS record runs past the end");
        if (out.size() < offset + length) out.resize(offset + length);
        if (run) {
            std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(offset), length, fill);
        } else {
            std::copy_n(patch.begin() + static_cast<std::ptrdiff_t>(r.pos), length,
                        out.begin() + static_cast<std::ptrdiff_t>(offset));
            r.pos += length;
        }
    }
}

// UPS and BPS end in three CRC-32s: input, output, then the patch's own (of all before it).
struct Footer {
    std::uint32_t source, target, patch;
};

std::optional<Footer> footer(Bytes patch) {
    if (patch.size() < 4 + 12) return std::nullopt;
    const std::size_t at = patch.size() - 12;
    return Footer{readLe32(patch, at), readLe32(patch, at + 4), readLe32(patch, at + 8)};
}

PatchResult applyUps(Bytes patch, std::vector<std::uint8_t>& game) {
    const auto f = footer(patch);
    if (!f) return damaged("the UPS patch is too short");
    if (crc32(patch.first(patch.size() - 4)) != f->patch)
        return damaged("the UPS patch's checksum is wrong");
    Reader r{patch, 4, patch.size() - 12};
    const std::uint64_t inputSize = r.number(), outputSize = r.number();
    if (r.failed) return damaged("the UPS header is cut short");

    // UPS works both ways: from the input to the output, or back.
    const std::uint32_t crc = crc32(game);
    std::uint64_t targetSize = 0;
    std::uint32_t targetCrc = 0;
    if (game.size() == inputSize && crc == f->source) {
        targetSize = outputSize;
        targetCrc = f->target;
    } else if (game.size() == outputSize && crc == f->target) {
        targetSize = inputSize;
        targetCrc = f->source;
    } else {
        return {PatchStatus::WrongGame,
                std::format("the UPS patch is for a {}-byte game with CRC-32 {:08X}", inputSize,
                            f->source)};
    }
    if (targetSize > kMaxPatchedSize) return damaged("the UPS patch makes too big a game");

    // The output starts as the input (cut or padded with zeros); hunks XOR bytes into it.
    std::vector<std::uint8_t> out = game;
    out.resize(static_cast<std::size_t>(targetSize), 0);
    std::uint64_t offset = 0;
    while (r.pos < r.end) {
        offset += r.number();
        for (;;) {
            const std::uint8_t x = r.byte();
            if (r.failed) return damaged("a UPS hunk is cut short");
            if (offset < out.size()) out[static_cast<std::size_t>(offset)] ^= x;
            ++offset;
            if (x == 0) break;
        }
        if (r.failed || offset > std::numeric_limits<std::uint64_t>::max() / 2)
            return damaged("the UPS patch is malformed");
    }
    if (crc32(out) != targetCrc) return damaged("the UPS patch's result has the wrong checksum");
    game = std::move(out);
    return {PatchStatus::Applied, {}};
}

PatchResult applyBps(Bytes patch, std::vector<std::uint8_t>& game) {
    const auto f = footer(patch);
    if (!f) return damaged("the BPS patch is too short");
    if (crc32(patch.first(patch.size() - 4)) != f->patch)
        return damaged("the BPS patch's checksum is wrong");
    Reader r{patch, 4, patch.size() - 12};
    const std::uint64_t sourceSize = r.number(), targetSize = r.number();
    const std::uint64_t metadata = r.number();
    if (r.failed || metadata > r.end - r.pos) return damaged("the BPS header is cut short");
    r.pos += static_cast<std::size_t>(metadata);
    if (game.size() != sourceSize || crc32(game) != f->source) {
        return {PatchStatus::WrongGame,
                std::format("the BPS patch is for a {}-byte game with CRC-32 {:08X}", sourceSize,
                            f->source)};
    }
    if (targetSize > kMaxPatchedSize) return damaged("the BPS patch makes too big a game");

    std::vector<std::uint8_t> out(static_cast<std::size_t>(targetSize));
    const std::size_t size = out.size();
    std::size_t written = 0;
    std::int64_t sourceAt = 0, targetAt = 0;
    const auto relative = [&](std::int64_t& at) {
        const std::uint64_t d = r.number();
        const auto step =
            static_cast<std::int64_t>(std::min<std::uint64_t>(d >> 1u, size + game.size()));
        at += (d & 1u) ? -step : step;
    };
    while (r.pos < r.end) {
        const std::uint64_t data = r.number();
        if (r.failed) return damaged("a BPS action is cut short");
        const std::uint64_t length = (data >> 2u) + 1;
        if (length > size - written) return damaged("a BPS action writes past the end");
        const auto n = static_cast<std::size_t>(length);
        switch (data & 3u) {
        case 0: // SourceRead: the source's bytes at the same place
            if (written + n > game.size()) return damaged("a BPS read runs past the source");
            std::copy_n(game.begin() + static_cast<std::ptrdiff_t>(written), n,
                        out.begin() + static_cast<std::ptrdiff_t>(written));
            break;
        case 1: // TargetRead: bytes from the patch
            if (n > r.end - r.pos) return damaged("a BPS action is cut short");
            std::copy_n(patch.begin() + static_cast<std::ptrdiff_t>(r.pos), n,
                        out.begin() + static_cast<std::ptrdiff_t>(written));
            r.pos += n;
            break;
        case 2: // SourceCopy: bytes from elsewhere in the source
            relative(sourceAt);
            if (r.failed || sourceAt < 0 || static_cast<std::uint64_t>(sourceAt) + n > game.size())
                return damaged("a BPS copy runs outside the source");
            std::copy_n(game.begin() + static_cast<std::ptrdiff_t>(sourceAt), n,
                        out.begin() + static_cast<std::ptrdiff_t>(written));
            sourceAt += static_cast<std::int64_t>(n);
            break;
        default: // TargetCopy: bytes already written, one at a time (they may overlap)
            relative(targetAt);
            if (r.failed || targetAt < 0 || static_cast<std::size_t>(targetAt) >= written)
                return damaged("a BPS copy runs outside the output");
            for (std::size_t i = 0; i < n; ++i) {
                out[written + i] = out[static_cast<std::size_t>(targetAt)];
                ++targetAt;
            }
            break;
        }
        written += n;
    }
    if (written != size || crc32(out) != f->target)
        return damaged("the BPS patch's result has the wrong checksum");
    game = std::move(out);
    return {PatchStatus::Applied, {}};
}

} // namespace

std::optional<PatchFormat> patchFormat(std::span<const std::uint8_t> patch) {
    const auto starts = [&](std::string_view magic) {
        return patch.size() >= magic.size() &&
               std::equal(magic.begin(), magic.end(), patch.begin(),
                          [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; });
    };
    if (starts("PATCH")) return PatchFormat::Ips;
    if (starts("UPS1")) return PatchFormat::Ups;
    if (starts("BPS1")) return PatchFormat::Bps;
    return std::nullopt;
}

std::string_view patchFormatName(PatchFormat format) {
    switch (format) {
    case PatchFormat::Ips: return "IPS";
    case PatchFormat::Ups: return "UPS";
    case PatchFormat::Bps: return "BPS";
    }
    return {};
}

PatchResult applyPatch(std::span<const std::uint8_t> patch, std::vector<std::uint8_t>& game) {
    const auto format = patchFormat(patch);
    if (!format) return {PatchStatus::Unknown, "not an IPS, UPS or BPS patch"};
    switch (*format) {
    case PatchFormat::Ips: return applyIps(patch, game);
    case PatchFormat::Ups: return applyUps(patch, game);
    case PatchFormat::Bps: return applyBps(patch, game);
    }
    return {};
}

std::vector<std::filesystem::path> patchCandidates(const std::filesystem::path& game) {
    std::vector<std::filesystem::path> out;
    for (const char* ext : {".bps", ".ups", ".ips", ".BPS", ".UPS", ".IPS"}) {
        auto p = game;
        p.replace_extension(ext);
        out.push_back(std::move(p));
    }
    return out;
}

} // namespace retroz::emu
