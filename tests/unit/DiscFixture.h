// Small disc images made in memory: ISO 9660 data, and .chd files (version 5) holding it, either
// uncompressed or packed the way chdman packs them.
#pragma once

#include <LzmaEnc.h>
#include <doctest.h>
#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::test {

using Bytes = std::vector<std::uint8_t>;

inline void put(Bytes& to, std::size_t at, std::string_view text) {
    if (to.size() < at + text.size()) to.resize(at + text.size());
    std::ranges::copy(text, to.begin() + static_cast<std::ptrdiff_t>(at));
}

inline void append(Bytes& to, std::span<const std::uint8_t> more) {
    to.insert(to.end(), more.begin(), more.end());
}

// Big-endian, as everything in a .chd is.
inline void putBig(Bytes& to, std::size_t at, std::uint64_t value, std::size_t bytes) {
    if (to.size() < at + bytes) to.resize(at + bytes);
    for (std::size_t i = 0; i < bytes; ++i)
        to[at + i] = static_cast<std::uint8_t>(value >> (8 * (bytes - 1 - i)));
}

enum class DiscKind { PlayStation, Psp, PspByDirectory, Unknown };

// An ISO of 2048-byte sectors. PspByDirectory shows itself only by a folder in its root
// directory, which is far enough in to need a second read.
inline Bytes makeIso(DiscKind kind, std::size_t sectors = 60) {
    constexpr std::size_t kDescriptor = 16 * 2048, kRoot = kDescriptor + 156, kDirectory = 50;
    Bytes iso(sectors * 2048);
    for (std::size_t s = 0; s < sectors; ++s) iso[s * 2048 + 2000] = static_cast<std::uint8_t>(s);
    put(iso, kDescriptor,
        "\x01"
        "CD001\x01");
    if (kind == DiscKind::PlayStation) put(iso, kDescriptor + 8, "PLAYSTATION");
    if (kind == DiscKind::Psp) put(iso, kDescriptor + 8, "PSP GAME");
    iso[kRoot] = 34;
    iso[kRoot + 2] = kDirectory; // little-endian extent and length (2048)
    iso[kRoot + 11] = 8;
    iso[kRoot + 25] = 2;
    if (kind == DiscKind::PspByDirectory) {
        const std::size_t entry = kDirectory * 2048;
        iso[entry] = 42;
        iso[entry + 25] = 2;
        iso[entry + 32] = 8;
        put(iso, entry + 33, "PSP_GAME");
    }
    return iso;
}

// The ISO's sectors with `before` and `after` bytes around each one. Raw sectors (16 or 24
// before) get their mode byte.
inline Bytes frameSectors(const Bytes& iso, std::size_t before, std::size_t after) {
    Bytes out;
    for (std::size_t at = 0; at < iso.size(); at += 2048) {
        Bytes frame(before);
        if (before >= 16) frame[15] = before == 16 ? 1 : 2;
        append(frame, std::span(iso).subspan(at, 2048));
        frame.resize(frame.size() + after);
        append(out, frame);
    }
    return out;
}

constexpr std::uint32_t chdTag(std::string_view name) {
    std::uint32_t tag = 0;
    for (const char c : name) tag = tag << 8u | static_cast<std::uint8_t>(c);
    return tag;
}

inline std::uint16_t chdCrc(std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xFFFF;
    for (const std::uint8_t b : bytes) {
        crc ^= static_cast<std::uint32_t>(b) << 8u;
        for (int i = 0; i < 8; ++i) crc = (crc & 0x8000u) ? (crc << 1u) ^ 0x1021u : crc << 1u;
    }
    return static_cast<std::uint16_t>(crc);
}

inline Bytes deflateRaw(std::span<const std::uint8_t> data) {
    mz_stream stream{};
    REQUIRE(mz_deflateInit2(&stream, MZ_BEST_COMPRESSION, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 9,
                            MZ_DEFAULT_STRATEGY) == MZ_OK);
    Bytes out(mz_deflateBound(&stream, static_cast<mz_ulong>(data.size())));
    stream.next_in = data.data();
    stream.avail_in = static_cast<unsigned>(data.size());
    stream.next_out = out.data();
    stream.avail_out = static_cast<unsigned>(out.size());
    REQUIRE(mz_deflate(&stream, MZ_FINISH) == MZ_STREAM_END);
    out.resize(stream.total_out);
    mz_deflateEnd(&stream);
    return out;
}

inline Bytes lzma(std::span<const std::uint8_t> data) {
    const ISzAlloc alloc{[](ISzAllocPtr, std::size_t size) { return std::malloc(size); },
                         [](ISzAllocPtr, void* p) { std::free(p); }};
    CLzmaEncHandle encoder = LzmaEnc_Create(&alloc);
    REQUIRE(encoder);
    CLzmaEncProps props;
    LzmaEncProps_Init(&props);
    props.level = 9;
    props.reduceSize = data.size();
    LzmaEncProps_Normalize(&props);
    REQUIRE(LzmaEnc_SetProps(encoder, &props) == SZ_OK);
    Bytes out(data.size() + 1024);
    SizeT size = out.size();
    REQUIRE(LzmaEnc_MemEncode(encoder, out.data(), &size, data.data(), data.size(), 0, nullptr,
                              &alloc, &alloc) == SZ_OK);
    LzmaEnc_Destroy(encoder, &alloc, &alloc);
    out.resize(size);
    return out;
}

struct ChdOptions {
    // "" (uncompressed), "zlib", "lzma", or their CD forms "cdzl" and "cdlz", which pack a
    // sector's data and its subcode apart.
    std::string codec;
    std::uint32_t unit = 2048;
    std::uint32_t hunk = 4 * 2048;
    std::vector<std::string> tracks;
    std::string_view trackTag = "CHT2";
};

inline Bytes makeChd(Bytes data, const ChdOptions& options) {
    const std::size_t hunk = options.hunk;
    const std::size_t logical = data.size();
    data.resize((data.size() + hunk - 1) / hunk * hunk);
    const std::size_t hunks = data.size() / hunk;
    const auto hunkAt = [&](std::size_t i) { return std::span(data).subspan(i * hunk, hunk); };

    Bytes chd(124);
    put(chd, 0, "MComprHD");
    putBig(chd, 8, 124, 4);
    putBig(chd, 12, 5, 4);
    if (!options.codec.empty()) putBig(chd, 16, chdTag(options.codec), 4);
    putBig(chd, 32, logical, 8);
    putBig(chd, 56, hunk, 4);
    putBig(chd, 60, options.unit, 4);
    putBig(chd, 40, chd.size(), 8); // the map comes next

    if (options.codec.empty()) {
        // Each hunk's place, in hunks.
        const std::size_t first = (chd.size() + hunks * 4 + hunk - 1) / hunk;
        for (std::size_t i = 0; i < hunks; ++i) putBig(chd, chd.size(), first + i, 4);
        chd.resize(first * hunk);
        append(chd, data);
    } else {
        const auto pack = options.codec == "lzma" || options.codec == "cdlz" ? lzma : deflateRaw;
        const bool cd = options.codec.starts_with("cd");
        std::string typeBits, placeBits; // the map: how each hunk is stored, then where
        const auto add = [](std::string& bits, std::uint64_t value, int count) {
            while (count-- > 0) bits += (value >> count) & 1u ? '1' : '0';
        };
        for (int i = 0; i < 16; ++i) add(typeBits, 4, 4); // a Huffman tree of plain 4-bit numbers
        Bytes packed, rawMap;
        for (std::size_t i = 0; i < hunks; ++i) {
            // A hunk like an earlier one refers to it.
            std::size_t same = 0;
            while (same < i && !std::ranges::equal(hunkAt(same), hunkAt(i))) ++same;
            Bytes entry(12);
            if (same < i) {
                add(typeBits, 5, 4);
                add(placeBits, same, 20);
                entry[0] = 5;
                putBig(entry, 4, same, 6);
            } else {
                Bytes stored;
                if (cd) {
                    const std::size_t frames = hunk / 2448;
                    Bytes sectors, subcode;
                    for (std::size_t f = 0; f < frames; ++f) {
                        append(sectors, hunkAt(i).subspan(f * 2448, 2352));
                        append(subcode, hunkAt(i).subspan(f * 2448 + 2352, 96));
                    }
                    const Bytes body = pack(sectors);
                    stored.resize((frames + 7) / 8); // no error correction to rebuild
                    putBig(stored, stored.size(), body.size(), hunk < 65536 ? 2 : 3);
                    append(stored, body);
                    append(stored, deflateRaw(subcode));
                } else {
                    stored = pack(hunkAt(i));
                }
                const auto crc = chdCrc(hunkAt(i));
                add(typeBits, 0, 4); // packed with the first codec
                add(placeBits, stored.size(), 24);
                add(placeBits, crc, 16);
                putBig(entry, 1, stored.size(), 3);
                putBig(entry, 4, packed.size(), 6); // completed below
                putBig(entry, 10, crc, 2);
                append(packed, stored);
            }
            append(rawMap, entry);
        }
        std::string all = typeBits + placeBits;
        all.resize((all.size() + 7) / 8 * 8, '0');
        const std::size_t first = 124 + 16 + all.size() / 8;
        // The map's checksum covers the entries as they are once unpacked.
        for (std::size_t i = 0; i < rawMap.size(); i += 12) {
            if (rawMap[i] == 5) continue;
            std::uint64_t offset = first;
            for (std::size_t b = 4; b < 10; ++b)
                offset += std::uint64_t{rawMap[i + b]} << (8 * (9 - b));
            putBig(rawMap, i + 4, offset, 6);
        }
        Bytes header(16);
        putBig(header, 0, all.size() / 8, 4);
        putBig(header, 4, first, 6);
        putBig(header, 10, chdCrc(rawMap), 2);
        header[12] = 24;
        header[13] = 20;
        append(chd, header);
        for (std::size_t i = 0; i < all.size(); i += 8)
            chd.push_back(static_cast<std::uint8_t>(std::stoul(all.substr(i, 8), nullptr, 2)));
        append(chd, packed);
    }

    std::size_t link = 48; // where the offset of the next piece of metadata goes
    for (const std::string& track : options.tracks) {
        putBig(chd, link, chd.size(), 8);
        const std::size_t at = chd.size();
        putBig(chd, at, chdTag(options.trackTag), 4);
        putBig(chd, at + 4, track.size() + 1, 4);
        putBig(chd, at + 8, 0, 8);
        put(chd, at + 16, track);
        chd.push_back(0);
        link = at + 8;
    }
    return chd;
}

// A CD .chd of one raw data track, like chdman's.
inline Bytes makeCdChd(const Bytes& iso, const std::string& codec) {
    return makeChd(
        frameSectors(iso, 24, 2448 - 24 - 2048),
        {codec,
         2448,
         4 * 2448,
         {"TRACK:1 TYPE:MODE2_RAW SUBTYPE:NONE FRAMES:" + std::to_string(iso.size() / 2048) +
          " PREGAP:0 PGTYPE:MODE1 PGSUB:RW POSTGAP:0"}});
}

} // namespace retroz::test
