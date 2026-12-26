#include "video/Frame.h"

#include <doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

using retroz::video::convertFrame;
using retroz::video::Frame;
using retroz::video::PixelFormat;
using retroz::video::rotateFrame;

namespace {

template <typename Pixel>
std::vector<std::uint8_t> makeImage(const std::vector<Pixel>& pixels, unsigned width,
                                    std::size_t pitch) {
    const std::size_t height = pixels.size() / width;
    std::vector<std::uint8_t> bytes(pitch * height, 0xAB); // padding is garbage on purpose
    for (std::size_t y = 0; y < height; ++y) {
        std::memcpy(bytes.data() + y * pitch, pixels.data() + y * width, width * sizeof(Pixel));
    }
    return bytes;
}

} // namespace

TEST_CASE("XRGB8888 keeps colors and forces alpha") {
    const std::vector<std::uint32_t> src = {0x00FF0000, 0x1200FF00, 0xFF0000FF, 0x00123456};
    const auto bytes = makeImage(src, 2, 2 * 4);
    Frame f;
    convertFrame(bytes.data(), 2, 2, 8, PixelFormat::XRGB8888, f);
    REQUIRE(f.pixels.size() == 4);
    CHECK(f.at(0, 0) == 0xFFFF0000);
    CHECK(f.at(1, 0) == 0xFF00FF00);
    CHECK(f.at(0, 1) == 0xFF0000FF);
    CHECK(f.at(1, 1) == 0xFF123456);
}

TEST_CASE("RGB565 expands full-intensity channels to 255") {
    const std::vector<std::uint16_t> src = {0xF800, 0x07E0, 0x001F, 0xFFFF, 0x0000, 0x8410};
    const auto bytes = makeImage(src, 6, 6 * 2);
    Frame f;
    convertFrame(bytes.data(), 6, 1, 12, PixelFormat::RGB565, f);
    CHECK(f.at(0, 0) == 0xFFFF0000);
    CHECK(f.at(1, 0) == 0xFF00FF00);
    CHECK(f.at(2, 0) == 0xFF0000FF);
    CHECK(f.at(3, 0) == 0xFFFFFFFF);
    CHECK(f.at(4, 0) == 0xFF000000);
    CHECK(f.at(5, 0) == 0xFF848284); // mid-grey: 5-bit 16 -> 132, 6-bit 32 -> 130
}

TEST_CASE("0RGB1555 expands channels and ignores the top bit") {
    const std::vector<std::uint16_t> src = {0x7C00, 0x03E0, 0x001F, 0xFFFF, 0x8000};
    const auto bytes = makeImage(src, 5, 5 * 2);
    Frame f;
    convertFrame(bytes.data(), 5, 1, 10, PixelFormat::RGB1555, f);
    CHECK(f.at(0, 0) == 0xFFFF0000);
    CHECK(f.at(1, 0) == 0xFF00FF00);
    CHECK(f.at(2, 0) == 0xFF0000FF);
    CHECK(f.at(3, 0) == 0xFFFFFFFF);
    CHECK(f.at(4, 0) == 0xFF000000);
}

TEST_CASE("pitch larger than the row is honored") {
    const std::vector<std::uint16_t> src = {0xF800, 0x001F, 0x07E0, 0xFFFF};
    const std::size_t pitch = 2 * 2 + 64;
    const auto bytes = makeImage(src, 2, pitch);
    Frame f;
    convertFrame(bytes.data(), 2, 2, pitch, PixelFormat::RGB565, f);
    CHECK(f.at(0, 0) == 0xFFFF0000);
    CHECK(f.at(1, 0) == 0xFF0000FF);
    CHECK(f.at(0, 1) == 0xFF00FF00);
    CHECK(f.at(1, 1) == 0xFFFFFFFF);
}

TEST_CASE("frame is resized when geometry changes") {
    const std::vector<std::uint32_t> big(8 * 4, 0x00FFFFFF);
    const auto bytes = makeImage(big, 8, 32);
    Frame f;
    convertFrame(bytes.data(), 8, 4, 32, PixelFormat::XRGB8888, f);
    CHECK(f.width == 8);
    CHECK(f.pixels.size() == 32);
    convertFrame(bytes.data(), 2, 2, 32, PixelFormat::XRGB8888, f);
    CHECK(f.width == 2);
    CHECK(f.height == 2);
    CHECK(f.pixels.size() == 4);
}

TEST_CASE("frames turn counter-clockwise by quarter turns") {
    // 1 2 3
    // 4 5 6
    const Frame in{3, 2, {1, 2, 3, 4, 5, 6}};
    Frame out;
    rotateFrame(in, 0, out);
    CHECK(out.width == 3);
    CHECK(out.pixels == in.pixels);
    rotateFrame(in, 1, out);
    CHECK(out.width == 2);
    CHECK(out.height == 3);
    CHECK(out.pixels == std::vector<std::uint32_t>{3, 6, 2, 5, 1, 4});
    rotateFrame(in, 2, out);
    CHECK(out.width == 3);
    CHECK(out.height == 2);
    CHECK(out.pixels == std::vector<std::uint32_t>{6, 5, 4, 3, 2, 1});
    rotateFrame(in, 3, out);
    CHECK(out.width == 2);
    CHECK(out.height == 3);
    CHECK(out.pixels == std::vector<std::uint32_t>{4, 1, 5, 2, 6, 3});
}
