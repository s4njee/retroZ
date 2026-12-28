#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace retroz::video {

// The libretro pixel formats a software-rendering core can choose.
enum class PixelFormat {
    RGB1555,  // RETRO_PIXEL_FORMAT_0RGB1555 (the default until the core says otherwise)
    XRGB8888, // RETRO_PIXEL_FORMAT_XRGB8888
    RGB565,   // RETRO_PIXEL_FORMAT_RGB565
};

const char* pixelFormatName(PixelFormat format);

// A frame in retroZ's internal format: tightly packed 0xFFRRGGBB pixels.
struct Frame {
    unsigned width = 0;
    unsigned height = 0;
    std::vector<std::uint32_t> pixels; // width * height

    std::uint32_t at(unsigned x, unsigned y) const { return pixels[y * width + x]; }
};

// Converts a core frame to `out` (resized as needed). `pitch` is the source row length in bytes.
// Alpha is always set to 0xFF so the result is deterministic regardless of the core's "X" bits.
void convertFrame(const void* src, unsigned width, unsigned height, std::size_t pitch,
                  PixelFormat format, Frame& out);

// Turns `in` counter-clockwise by `quarterTurns` (0-3, RETRO_ENVIRONMENT_SET_ROTATION's values)
// into `out`, which must be another frame. Odd turns swap the width and height.
void rotateFrame(const Frame& in, unsigned quarterTurns, Frame& out);

} // namespace retroz::video
