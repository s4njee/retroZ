// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/FileList.h"

#include "systems/Systems.h"
#include "util/File.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <numeric>

namespace fs = std::filesystem;

namespace retroz::gui {
namespace {

char fold(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

int compareNoCase(std::string_view a, std::string_view b, std::size_t limit) {
    for (std::size_t i = 0; i < limit; ++i) {
        const int ca = i < a.size() ? static_cast<unsigned char>(fold(a[i])) : 0;
        const int cb = i < b.size() ? static_cast<unsigned char>(fold(b[i])) : 0;
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

// --- get_rom_name -----------------------------------------------------------------------------

constexpr std::size_t kHeaderSize = 512;
constexpr std::size_t kInfoLen = 0xFF - 0xC0;
constexpr std::size_t kNameLen = 21;

bool validChecksum(const std::uint8_t* b) {
    return b[28] + (b[29] << 8) + b[30] + (b[31] << 8) == 0xFFFF;
}

// InfoScore. ZSNES's valid_reset also looked at the opcodes at the reset vector, but in the
// GUI it read them from whatever ROM was loaded at the time; retroZ scores the vector alone.
int infoScore(const std::uint8_t* b) {
    const unsigned reset = b[60] | (static_cast<unsigned>(b[61]) << 8);
    int score = (reset != 0xFFFF && (reset & 0x8000)) ? 2 : -4;
    if (validChecksum(b)) score += 5;
    if (b[26] == 0x33) score += 3;
    if (b[23] == 0) score += 2;
    if (b[23] >= 7 && (1u << (b[23] - 7)) > 48) score -= 2;
    if (b[24] < 28 && (8u << b[24]) > 1024) score -= 2;
    if (b[25] < 14) score += 2;
    for (std::size_t i = 0; i < 20; ++i) {
        if (b[i] && (b[i] < 32 || b[i] > 126)) {
            score -= 2;
            break;
        }
    }
    if (b[24] == 32 || b[24] == 33 || b[24] == 48 || b[24] == 49) score += 2;
    return score;
}

std::string nameFrom(const std::uint8_t* b) {
    std::string s(reinterpret_cast<const char*>(b), kNameLen);
    if (const auto nul = s.find('\0'); nul != std::string::npos) s.resize(nul);
    return s;
}

} // namespace

bool lessNoCase(std::string_view a, std::string_view b) {
    return compareNoCase(a, b, std::max(a.size(), b.size()) + 1) < 0;
}

std::string snesHeaderName(std::span<const std::uint8_t> file) {
    const std::size_t size = file.size();
    if (size < 0x8000 || size > 0x600000 + kHeaderSize) return "** INVALID FILE **";

    int hasHead = 0, noHead = 0;
    const std::size_t remain = size & 0x7FFF;
    if (remain == 0) noHead += 3;
    if (remain == kHeaderSize) hasHead += 2;
    const std::uint8_t* h = file.data();
    const unsigned sum = std::accumulate(h, h + kHeaderSize, 0u);
    if (sum < 2500) hasHead += 2;
    if (h[8] == 0xAA && h[9] == 0xBB && h[10] == 4) {
        hasHead += 3; // SMC/SWC
    } else if ((h[4] == 0x77 && h[5] == 0x83) || (h[4] == 0xDD && h[5] == 0x82) ||
               (h[4] == 0xDD && h[5] == 2) || (h[4] == 0xF7 && h[5] == 0x83) ||
               (h[4] == 0xFD && h[5] == 0x82) || (h[4] == 0x00 && h[5] == 0x80) ||
               (h[4] == 0x47 && h[5] == 0x83) || (h[4] == 0x11 && h[5] == 2)) {
        hasHead += 2; // FIG
    } else if (std::memcmp(h, "GAME DOCTOR SF 3", 16) == 0) {
        hasHead += 5;
    }
    const std::size_t headerSize = hasHead > noHead ? kHeaderSize : 0;
    const std::size_t romSize = size - headerSize;
    const auto block = [&](std::size_t offset) -> const std::uint8_t* {
        return offset + kInfoLen <= size ? file.data() + offset : nullptr;
    };

    if (romSize >= 0x500000) {
        if (const auto* b = block(0x40FFC0 + headerSize); b && infoScore(b) > 1) return nameFrom(b);
    }
    if (romSize >= 0x10000) {
        const auto* lo = block(0x7FC0 + headerSize);
        const auto* hi = block(0xFFC0 + headerSize);
        if (!lo || !hi) return "** INVALID FILE **";
        const int loScore = infoScore(lo);
        const int hiScore = infoScore(hi);
        std::string name = nameFrom(loScore > hiScore ? lo : hi);
        if (romSize >= 0x20000) {
            if (const auto* il = block(romSize / 2 + 0x7FC0 + headerSize)) {
                const int interleaved = infoScore(il) / 2;
                if (interleaved > loScore && interleaved > hiScore) name = nameFrom(il);
            }
        }
        return name;
    }
    const auto* b = block(0x7FC0 + headerSize);
    return b ? nameFrom(b) : "** INVALID FILE **";
}

std::string snesHeaderName(const fs::path& path) {
    const std::string ext = file::extensionLower(path);
    std::string fileName = platform::pathToUtf8(path.filename());
    if (ext == "zip" || ext == "gz" || ext == "jma" || ext == "7z") return fileName;
    if (ext == "iso" || ext == "gcm") {
        // A plain GameCube or Wii image: the title in its disc header (retroZ addition).
        std::array<std::uint8_t, 0x60> header{};
        std::ifstream stream(path, std::ios::binary);
        stream.read(reinterpret_cast<char*>(header.data()), header.size());
        if (stream.gcount() == static_cast<std::streamsize>(header.size())) {
            if (auto title = systems::discTitle(header); !title.empty()) return title;
        }
        return fileName;
    }
    if (ext != "sfc" && ext != "smc" && ext != "swc" && ext != "fig" && ext != "bs" &&
        ext != "st" && ext != "mgd" && ext != "ufo" && ext != "gd3" && ext != "gd7" &&
        ext != "dx2" && ext != "048" && ext != "058" && ext != "078" && ext != "1" && ext != "a" &&
        ext != "usa" && ext != "eur" && ext != "jap" && ext != "aus") {
        return fileName; // not a SNES ROM: retroZ shows its file name
    }
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) return "** READ FAILURE **";
    if (size < 0x8000 || size > 0x600000 + kHeaderSize) return "** INVALID FILE **";
    const auto bytes = file::readAll(path);
    if (!bytes) return "** READ FAILURE **";
    return snesHeaderName(*bytes);
}

DirListing listDirectory(const fs::path& dir, const ListOptions& options,
                         const std::atomic<bool>* cancelled) {
    if (cancelled && cancelled->load()) return {};
    DirListing out;
    out.dir = dir;
    std::vector<DirEntry> subdirs;

    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (cancelled && cancelled->load()) return {};
        const fs::directory_entry& entry = *it;
        std::string name = platform::pathToUtf8(entry.path().filename());
        if (name.empty() || name.front() == '.') continue;
        std::error_code typeEc;
        if (entry.is_directory(typeEc)) {
            subdirs.push_back({std::move(name), entry.path()});
            continue;
        }
        if (!entry.is_regular_file(typeEc)) continue;
        if (!options.showAllExtensions && (!options.isGame || !options.isGame(entry.path())))
            continue;
        out.shown.push_back(options.headerNames ? snesHeaderName(entry.path()) : name);
        out.names.push_back(std::move(name));
    }
    if (cancelled && cancelled->load()) return {};
    out.unavailable = static_cast<bool>(ec);
    if (out.unavailable) {
        out.names.clear();
        out.shown.clear();
        subdirs.clear();
    }

    // Files sort by what is shown, the real names following along (swapfiles).
    std::vector<std::size_t> order(out.names.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        return lessNoCase(out.shown[a], out.shown[b]);
    });
    std::vector<std::string> names, shown;
    names.reserve(order.size());
    shown.reserve(order.size());
    for (const std::size_t i : order) {
        names.push_back(std::move(out.names[i]));
        shown.push_back(std::move(out.shown[i]));
    }
    out.names = std::move(names);
    out.shown = std::move(shown);

    std::ranges::stable_sort(
        subdirs, [](const DirEntry& a, const DirEntry& b) { return lessNoCase(a.label, b.label); });
    const fs::path parent = dir.parent_path();
    if (dir.has_relative_path() && parent != dir) out.dirs.push_back({"..", parent});
    for (auto& d : subdirs) out.dirs.push_back(std::move(d));
    for (const auto& v : options.volumes) out.dirs.push_back({"[" + v.label + "]", v.path});
    return out;
}

std::optional<int> jumpTo(std::span<const std::string> sorted, std::string_view prefix) {
    int start = 0;
    int end = static_cast<int>(sorted.size()) - 1;
    while (start <= end) {
        int mid = (start + end) >> 1;
        const int pos = compareNoCase(sorted[static_cast<std::size_t>(mid)], prefix, prefix.size());
        if (pos == 0) {
            int found = mid;
            // Walk back to the first match.
            while (mid >= 0 && compareNoCase(sorted[static_cast<std::size_t>(mid)], prefix,
                                             prefix.size()) == 0) {
                found = mid--;
            }
            return found;
        }
        if (pos > 0) {
            end = mid - 1;
        } else {
            start = mid + 1;
        }
    }
    return std::nullopt;
}

int centeredView(int offset, int entries, int viewable) {
    const int mid = viewable >> 1;
    const int view = offset < entries - mid ? offset - mid : entries - viewable;
    return std::max(view, 0);
}

} // namespace retroz::gui
