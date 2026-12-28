#include "emu/Snapshot.h"

#include "systems/Systems.h"
#include "util/File.h"
#include "util/Png.h"

#include <format>
#include <system_error>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

void le16(std::vector<std::uint8_t>& out, unsigned v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void le32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8u * i)));
}

} // namespace

std::optional<fs::path> nextSnapshotPath(const fs::path& dir, const fs::path& rom,
                                         std::string_view extension) {
    for (int i = 0; i < 100000; ++i) {
        auto candidate =
            dir / systems::gameName(rom).concat(std::format("_{:05}.{}", i, extension));
        std::error_code ec;
        if (!fs::exists(candidate, ec) && !ec) return candidate;
    }
    return std::nullopt;
}

std::vector<std::uint8_t> encodeBmp(const video::Frame& frame) {
    const std::uint32_t rowBytes = (frame.width * 3 + 3) & ~3u;
    const std::uint32_t imageBytes = rowBytes * frame.height;
    std::vector<std::uint8_t> out;
    out.reserve(54 + imageBytes);
    out.push_back('B');
    out.push_back('M');
    le32(out, 54 + imageBytes); // file size
    le32(out, 0);
    le32(out, 54); // pixel data offset
    le32(out, 40); // BITMAPINFOHEADER
    le32(out, frame.width);
    le32(out, frame.height); // positive: bottom-up rows
    le16(out, 1);            // planes
    le16(out, 24);           // bits per pixel
    le32(out, 0);            // BI_RGB
    le32(out, imageBytes);
    le32(out, 2835); // 72 DPI
    le32(out, 2835);
    le32(out, 0);
    le32(out, 0);
    for (unsigned y = frame.height; y-- > 0;) {
        for (unsigned x = 0; x < frame.width; ++x) {
            const std::uint32_t p = frame.at(x, y);
            out.push_back(static_cast<std::uint8_t>(p));        // blue
            out.push_back(static_cast<std::uint8_t>(p >> 8u));  // green
            out.push_back(static_cast<std::uint8_t>(p >> 16u)); // red
        }
        for (std::uint32_t pad = frame.width * 3; pad < rowBytes; ++pad) out.push_back(0);
    }
    return out;
}

std::string saveSnapshot(const fs::path& dir, const fs::path& rom, const video::Frame& frame,
                         bool png, fs::path* written) {
    if (frame.width == 0 || frame.height == 0) return "There is no picture to save";
    const auto path = nextSnapshotPath(dir, rom, png ? "png" : "bmp");
    if (!path) return "Too many snapshots";
    auto error = png ? png::write(*path, frame) : file::writeAtomic(*path, encodeBmp(frame));
    if (error.empty() && written) *written = *path;
    return error;
}

} // namespace retroz::emu
