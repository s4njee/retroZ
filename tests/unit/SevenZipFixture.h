// Small .7z archives made in memory. Their headers are plain, not packed, so the fuzzer can change
// them too (fuzz/corpus/archive).
#pragma once

#include <LzmaEnc.h>
#include <doctest.h>
#include <miniz.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace retroz::test {

struct SevenZip {
    using Bytes = std::vector<std::uint8_t>;
    enum class Packing {
        Copy,
        Lzma,
        LzmaDelta, // after the delta filter
        LzmaX86,   // with the x86 filter, which leaves data without calls and jumps as it is
        CopyBcj2,  // the same for BCJ2, which splits its input into four streams
        Ppmd,      // named, but not really packed: retroZ can't read it
        Aes,       // likewise
    };

    // Files packed together in one block, as (path, contents). A path is ASCII.
    void add(const std::vector<std::pair<std::string, std::string>>& files,
             Packing packing = Packing::Lzma) {
        Block block;
        for (const auto& [path, contents] : files) {
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(contents.data());
            block.sizes.push_back(contents.size());
            block.crcs.push_back(
                static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes, contents.size())));
            block.data.insert(block.data.end(), bytes, bytes + contents.size());
            entries_.push_back({path, false});
        }
        block.packing = packing;
        blocks_.push_back(std::move(block));
    }
    void addFolder(const std::string& path) { entries_.push_back({path, true}); }

    // `claimedSize` replaces the size the first block says it unpacks to.
    Bytes finish(std::uint64_t claimedSize = 0) const {
        Bytes packed, packSizes, folders, unpackSizes, counts, sizes, crcs;
        std::uint64_t packStreams = 0;
        for (const auto& block : blocks_) {
            const std::uint64_t size = claimedSize && &block == &blocks_.front()
                                           ? claimedSize
                                           : std::uint64_t{block.data.size()};
            const auto pack = [&](const Bytes& stream) {
                number(packSizes, stream.size());
                packed.insert(packed.end(), stream.begin(), stream.end());
                ++packStreams;
            };
            const auto plain = [&](std::initializer_list<std::uint8_t> folder) {
                folders.insert(folders.end(), folder);
                pack(block.data);
                number(unpackSizes, size);
            };
            switch (block.packing) {
            case Packing::Copy: plain({1, 0x01, 0x00}); break;
            case Packing::Ppmd: plain({1, 0x23, 0x03, 0x04, 0x01, 5, 6, 0, 0, 1, 0}); break;
            case Packing::Aes: plain({1, 0x24, 0x06, 0xF1, 0x07, 0x01, 1, 0}); break;
            case Packing::CopyBcj2:
                // Three copied streams, joined by a coder with four inputs; the fourth is packed
                // as it is.
                folders.insert(folders.end(),
                               {4, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x14, 0x03, 0x03, 0x01, 0x1B,
                                4, 1,    5,    0,    4,    1,    3,    2,    2,    6,    1,    0});
                pack(block.data);
                pack(Bytes(5));
                pack({});
                pack({});
                for (const std::uint64_t part : {std::uint64_t{0}, std::uint64_t{0}, size, size})
                    number(unpackSizes, part);
                break;
            default: {
                Bytes data = block.data;
                if (block.packing == Packing::LzmaDelta)
                    std::adjacent_difference(block.data.begin(), block.data.end(), data.begin());
                Bytes props;
                pack(lzma(data, props));
                folders.insert(folders.end(),
                               {static_cast<std::uint8_t>(block.packing == Packing::Lzma ? 1 : 2),
                                0x23, 0x03, 0x01, 0x01, 5});
                folders.insert(folders.end(), props.begin(), props.end());
                number(unpackSizes, size);
                if (block.packing == Packing::LzmaDelta)
                    folders.insert(folders.end(), {0x21, 0x03, 1, 0, 1, 0});
                if (block.packing == Packing::LzmaX86)
                    folders.insert(folders.end(), {0x04, 0x03, 0x03, 0x01, 0x03, 1, 0});
                if (block.packing != Packing::Lzma) number(unpackSizes, size);
            }
            }
            number(counts, block.sizes.size());
            for (std::size_t i = 0; i < block.sizes.size(); ++i) {
                if (i + 1 < block.sizes.size()) number(sizes, block.sizes[i]);
                little(crcs, block.crcs[i], 4);
            }
        }

        Bytes header{0x01};
        const auto add = [&](const Bytes& more) {
            header.insert(header.end(), more.begin(), more.end());
        };
        if (!blocks_.empty()) {
            add({0x04, 0x06, 0});
            number(header, packStreams);
            add({0x09});
            add(packSizes);
            add({0x00, 0x07, 0x0B});
            number(header, blocks_.size());
            add({0});
            add(folders);
            add({0x0C});
            add(unpackSizes);
            add({0x00, 0x08, 0x0D});
            add(counts);
            add({0x09});
            add(sizes);
            add({0x0A, 1});
            add(crcs);
            add({0x00, 0x00});
        }
        add({0x05});
        number(header, entries_.size());
        Bytes empty((entries_.size() + 7) / 8);
        Bytes names{0};
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].folder) empty[i / 8] |= static_cast<std::uint8_t>(0x80 >> (i % 8));
            for (const char c : entries_[i].path + '\0')
                little(names, static_cast<unsigned char>(c), 2);
        }
        add({0x0E});
        number(header, empty.size());
        add(empty);
        add({0x11});
        number(header, names.size());
        add(names);
        add({0x00, 0x00});

        Bytes start;
        little(start, packed.size(), 8);
        little(start, header.size(), 8);
        little(start, mz_crc32(MZ_CRC32_INIT, header.data(), header.size()), 4);
        Bytes out{'7', 'z', 0xBC, 0xAF, 0x27, 0x1C, 0, 4};
        little(out, mz_crc32(MZ_CRC32_INIT, start.data(), start.size()), 4);
        for (const auto& part : {start, packed, header})
            out.insert(out.end(), part.begin(), part.end());
        return out;
    }

private:
    struct Block {
        Bytes data;
        std::vector<std::uint64_t> sizes;
        std::vector<std::uint32_t> crcs;
        Packing packing = Packing::Lzma;
    };
    struct Entry {
        std::string path;
        bool folder;
    };

    static void little(Bytes& to, std::uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) to.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
    // The format's numbers: the first byte's leading ones count the bytes that follow.
    static void number(Bytes& to, std::uint64_t value) {
        if (value < 0x80) {
            to.push_back(static_cast<std::uint8_t>(value));
            return;
        }
        to.push_back(0xFF);
        little(to, value, 8);
    }
    static Bytes lzma(const Bytes& data, Bytes& props) {
        const ISzAlloc memory{[](ISzAllocPtr, std::size_t size) { return std::malloc(size); },
                              [](ISzAllocPtr, void* address) { std::free(address); }};
        CLzmaEncProps settings;
        LzmaEncProps_Init(&settings);
        settings.dictSize = 1 << 16;
        Bytes out(data.size() * 2 + 1024);
        props.resize(LZMA_PROPS_SIZE);
        std::size_t size = out.size(), propsSize = props.size();
        REQUIRE(LzmaEncode(out.data(), &size, data.data(), data.size(), &settings, props.data(),
                           &propsSize, 0, nullptr, &memory, &memory) == SZ_OK);
        out.resize(size);
        return out;
    }

    std::vector<Block> blocks_;
    std::vector<Entry> entries_;
};

} // namespace retroz::test
