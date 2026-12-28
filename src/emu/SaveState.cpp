#include "emu/SaveState.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <limits>

namespace retroz::emu {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic{'R', 'Z', 'S', 'T', 'A', 'T', 'E', 0x1A};
constexpr std::uint32_t kDeflatedStateFormat = 2;
constexpr std::size_t kCompressFrom = 8u * 1024u * 1024u;
constexpr std::size_t kMaxInflatedState = 512u * 1024u * 1024u;

void putU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v >> 8u));
}

void putU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8u * i)));
}

void putU64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (unsigned i = 0; i < 8; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8u * i)));
}

void putString(std::vector<std::uint8_t>& out, const std::string& s) {
    const auto size = std::min<std::size_t>(s.size(), std::numeric_limits<std::uint16_t>::max());
    putU16(out, static_cast<std::uint16_t>(size));
    out.insert(out.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(size));
}

// Reads little-endian values from a byte span, failing (not crashing) past its end.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    bool bytes(std::size_t n, std::span<const std::uint8_t>& out) {
        if (n > bytes_.size() - pos_) return false;
        out = bytes_.subspan(pos_, n);
        pos_ += n;
        return true;
    }
    template <typename T>
    bool integer(T& out) {
        std::span<const std::uint8_t> raw;
        if (!bytes(sizeof(T), raw)) return false;
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) v |= std::uint64_t{raw[i]} << (8u * i);
        out = static_cast<T>(v);
        return true;
    }
    bool string(std::string& out) {
        std::uint16_t size = 0;
        std::span<const std::uint8_t> raw;
        if (!integer(size) || !bytes(size, raw)) return false;
        out.assign(raw.begin(), raw.end());
        return true;
    }
    bool atEnd() const { return pos_ == bytes_.size(); }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t pos_ = 0;
};

// The ZSNES filter: drop each channel's lowest bit, then halve, so two halves add up without
// carrying into the next channel.
std::uint32_t average(std::uint32_t a, std::uint32_t b) {
    return 0xFF000000u | (((a & 0xFEFEFEu) >> 1u) + ((b & 0xFEFEFEu) >> 1u));
}

} // namespace

std::string stateExtension(int slot) {
    if (slot == kAutoState) return "zss";
    if (slot <= 0 || slot >= kStateSlots) return "zst";
    if (slot < 10) return std::format("zs{}", slot);
    return std::format("z{}", slot);
}

std::filesystem::path statePath(const std::filesystem::path& dir, const std::filesystem::path& rom,
                                int slot) {
    return dir / rom.stem().concat("." + stateExtension(slot));
}

video::Frame captureThumbnail(const video::Frame& game) {
    video::Frame thumb;
    if (game.width == 0 || game.height == 0 || game.pixels.empty()) return thumb;
    thumb.width = kThumbnailWidth;
    thumb.height = kThumbnailHeight;
    thumb.pixels.resize(std::size_t{kThumbnailWidth} * kThumbnailHeight);
    // A pixel of the 256x224 picture the thumbnail is taken from.
    const auto at = [&](unsigned x, unsigned y) {
        return game.at(x * game.width / 256, y * game.height / 224);
    };
    for (unsigned j = 0; j < kThumbnailHeight; ++j) {
        for (unsigned i = 0; i < kThumbnailWidth; ++i) {
            const unsigned x = i * 4;
            const unsigned y = j * 4;
            const auto line1 = average(at(x, y), at(x + 2, y));
            const auto line2 = average(at(x, y + 1), at(x + 2, y + 1));
            thumb.pixels[std::size_t{j} * kThumbnailWidth + i] = average(line1, line2);
        }
    }
    return thumb;
}

std::vector<std::uint8_t> encodeState(const StateInfo& info,
                                      std::span<const std::uint8_t> payload) {
    std::vector<std::uint8_t> compressed;
    if (payload.size() >= kCompressFrom && payload.size() <= kMaxInflatedState) {
        // Version 2 needs one extra length. Keep writing version 1 when deflate cannot
        // save enough space for that field.
        mz_ulong stored = static_cast<mz_ulong>(payload.size() - sizeof(std::uint64_t) - 1);
        compressed.resize(stored);
        if (mz_compress2(compressed.data(), &stored, payload.data(),
                         static_cast<mz_ulong>(payload.size()), MZ_BEST_SPEED) == MZ_OK) {
            compressed.resize(stored);
        } else {
            compressed.clear();
        }
    }
    std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
    putU32(out, compressed.empty() ? kStateFormatVersion : kDeflatedStateFormat);
    putU64(out, static_cast<std::uint64_t>(info.timestamp));
    putString(out, info.coreName);
    putString(out, info.coreVersion);
    const auto& t = info.thumbnail;
    const bool hasThumb = t.width > 0 && t.height > 0 && t.width <= 0xFFFF && t.height <= 0xFFFF &&
                          t.pixels.size() == std::size_t{t.width} * t.height;
    putU16(out, hasThumb ? static_cast<std::uint16_t>(t.width) : 0);
    putU16(out, hasThumb ? static_cast<std::uint16_t>(t.height) : 0);
    if (hasThumb) {
        for (const std::uint32_t p : t.pixels) {
            out.push_back(static_cast<std::uint8_t>(p >> 16u));
            out.push_back(static_cast<std::uint8_t>(p >> 8u));
            out.push_back(static_cast<std::uint8_t>(p));
        }
    }
    if (!compressed.empty()) putU64(out, payload.size());
    const auto stored = compressed.empty() ? payload : std::span<const std::uint8_t>(compressed);
    putU64(out, stored.size());
    out.insert(out.end(), stored.begin(), stored.end());
    return out;
}

namespace {

std::optional<StateFile> readState(std::span<const std::uint8_t> bytes, std::string& error,
                                   bool thumbnailOnly) {
    Reader r(bytes);
    std::span<const std::uint8_t> magic;
    if (!r.bytes(kMagic.size(), magic) || !std::ranges::equal(magic, kMagic)) {
        error = "not a retroZ savestate";
        return std::nullopt;
    }
    std::uint32_t version = 0;
    if (!r.integer(version)) {
        error = "truncated savestate";
        return std::nullopt;
    }
    const bool deflated = version == kDeflatedStateFormat;
    if (version != kStateFormatVersion && !deflated) {
        error = std::format("savestate format {} is not supported", version);
        return std::nullopt;
    }
    StateFile state;
    std::uint64_t timestamp = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::span<const std::uint8_t> rgb;
    std::uint64_t originalSize = 0;
    std::uint64_t payloadSize = 0;
    std::span<const std::uint8_t> payload;
    if (!r.integer(timestamp) || !r.string(state.info.coreName) ||
        !r.string(state.info.coreVersion) || !r.integer(width) || !r.integer(height) ||
        !r.bytes(std::size_t{width} * height * 3, rgb) ||
        (deflated && !r.integer(originalSize)) || !r.integer(payloadSize) ||
        payloadSize > bytes.size() || !r.bytes(static_cast<std::size_t>(payloadSize), payload) ||
        !r.atEnd()) {
        error = "truncated savestate";
        return std::nullopt;
    }
    state.info.timestamp = static_cast<std::int64_t>(timestamp);
    if (width > 0 && height > 0) {
        auto& t = state.info.thumbnail;
        t.width = width;
        t.height = height;
        t.pixels.resize(std::size_t{width} * height);
        for (std::size_t i = 0; i < t.pixels.size(); ++i) {
            t.pixels[i] = 0xFF000000u | (std::uint32_t{rgb[i * 3]} << 16u) |
                          (std::uint32_t{rgb[i * 3 + 1]} << 8u) | rgb[i * 3 + 2];
        }
    }
    if (thumbnailOnly) return state;
    if (!deflated) {
        state.payload.assign(payload.begin(), payload.end());
        return state;
    }
    if (originalSize == 0 || originalSize > kMaxInflatedState || payloadSize >= originalSize) {
        error = "invalid deflated savestate size";
        return std::nullopt;
    }
    state.payload.resize(static_cast<std::size_t>(originalSize));
    auto inflated = static_cast<mz_ulong>(originalSize);
    auto consumed = static_cast<mz_ulong>(payloadSize);
    if (mz_uncompress2(state.payload.data(), &inflated, payload.data(), &consumed) != MZ_OK ||
        inflated != originalSize || consumed != payloadSize) {
        error = "damaged deflated savestate";
        return std::nullopt;
    }
    return state;
}

} // namespace

std::optional<StateFile> decodeState(std::span<const std::uint8_t> bytes, std::string& error) {
    return readState(bytes, error, false);
}

video::Frame stateThumbnail(std::span<const std::uint8_t> bytes) {
    std::string error;
    auto state = readState(bytes, error, true);
    return state ? std::move(state->info.thumbnail) : video::Frame{};
}

} // namespace retroz::emu
