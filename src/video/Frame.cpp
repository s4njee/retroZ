#include "video/Frame.h"

#include <cstring>

namespace retroz::video {
namespace {

constexpr std::uint32_t expand5(std::uint32_t v) { return (v << 3u) | (v >> 2u); }
constexpr std::uint32_t expand6(std::uint32_t v) { return (v << 2u) | (v >> 4u); }

constexpr std::uint32_t pack(std::uint32_t r, std::uint32_t g, std::uint32_t b) {
    return 0xFF000000u | (r << 16u) | (g << 8u) | b;
}

} // namespace

const char* pixelFormatName(PixelFormat format) {
    switch (format) {
    case PixelFormat::RGB1555: return "0RGB1555";
    case PixelFormat::XRGB8888: return "XRGB8888";
    case PixelFormat::RGB565: return "RGB565";
    }
    return "?";
}

void convertFrame(const void* src, unsigned width, unsigned height, std::size_t pitch,
                  PixelFormat format, Frame& out) {
    out.width = width;
    out.height = height;
    out.pixels.resize(static_cast<std::size_t>(width) * height);

    const auto* srcBytes = static_cast<const std::uint8_t*>(src);
    for (unsigned y = 0; y < height; ++y) {
        const std::uint8_t* row = srcBytes + y * pitch;
        std::uint32_t* dst = out.pixels.data() + static_cast<std::size_t>(y) * width;

        switch (format) {
        case PixelFormat::XRGB8888: {
            for (unsigned x = 0; x < width; ++x) {
                std::uint32_t p;
                std::memcpy(&p, row + std::size_t{x} * 4, 4);
                dst[x] = p | 0xFF000000u;
            }
            break;
        }
        case PixelFormat::RGB565: {
            for (unsigned x = 0; x < width; ++x) {
                std::uint16_t raw;
                std::memcpy(&raw, row + std::size_t{x} * 2, 2);
                const std::uint32_t p = raw;
                dst[x] = pack(expand5((p >> 11u) & 0x1Fu), expand6((p >> 5u) & 0x3Fu),
                              expand5(p & 0x1Fu));
            }
            break;
        }
        case PixelFormat::RGB1555: {
            for (unsigned x = 0; x < width; ++x) {
                std::uint16_t raw;
                std::memcpy(&raw, row + std::size_t{x} * 2, 2);
                const std::uint32_t p = raw;
                dst[x] = pack(expand5((p >> 10u) & 0x1Fu), expand5((p >> 5u) & 0x1Fu),
                              expand5(p & 0x1Fu));
            }
            break;
        }
        }
    }
}

void rotateFrame(const Frame& in, unsigned quarterTurns, Frame& out) {
    const bool swap = (quarterTurns & 1u) != 0;
    out.width = swap ? in.height : in.width;
    out.height = swap ? in.width : in.height;
    out.pixels.resize(in.pixels.size());
    // HwRenderer's rotation shader maps coordinates the same way.
    auto dst = out.pixels.begin();
    for (unsigned y = 0; y < out.height; ++y) {
        for (unsigned x = 0; x < out.width; ++x) {
            switch (quarterTurns & 3u) {
            case 0: *dst++ = in.at(x, y); break;
            case 1: *dst++ = in.at(in.width - 1 - y, x); break;
            case 2: *dst++ = in.at(in.width - 1 - x, in.height - 1 - y); break;
            case 3: *dst++ = in.at(y, in.height - 1 - x); break;
            }
        }
    }
}

} // namespace retroz::video
