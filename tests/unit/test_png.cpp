#include "util/Png.h"

#include "TestUtil.h"

#include <doctest.h>
#include <miniz.h>

#include <cstring>

namespace png = retroz::png;
using retroz::video::Frame;

namespace {

Frame pattern(unsigned w, unsigned h) {
    Frame f;
    f.width = w;
    f.height = h;
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            f.pixels.push_back(0xFF000000u | (x * 7u % 256u) << 16 | (y * 13u % 256u) << 8 |
                               ((x + y) % 256u));
        }
    }
    return f;
}

void putBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(static_cast<std::uint8_t>(v >> s));
}

void chunk(std::vector<std::uint8_t>& out, const char* type,
           const std::vector<std::uint8_t>& data) {
    putBe32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> crcData(type, type + 4);
    crcData.insert(crcData.end(), data.begin(), data.end());
    out.insert(out.end(), crcData.begin(), crcData.end());
    putBe32(out,
            static_cast<std::uint32_t>(mz_crc32(MZ_CRC32_INIT, crcData.data(), crcData.size())));
}

// A 3x2 RGBA PNG whose rows use the Sub and Paeth filters, as other tools write them.
std::vector<std::uint8_t> filteredRgba() {
    // Row 0 (Sub): pixels (10,20,30,255) (20,40,60,255) (30,60,90,255).
    // Row 1 (Paeth): every byte equal to the pixel above.
    std::vector<std::uint8_t> raw = {1, 10, 20, 30, 255, 10, 20, 30, 0, 10, 20, 30, 0,
                                     4, 0,  0,  0,  0,   0,  0,  0,  0, 0,  0,  0,  0};
    std::size_t len = 0;
    void* z = tdefl_compress_mem_to_heap(raw.data(), raw.size(), &len, TDEFL_WRITE_ZLIB_HEADER);
    std::vector<std::uint8_t> zdata(static_cast<std::uint8_t*>(z),
                                    static_cast<std::uint8_t*>(z) + len);
    mz_free(z);

    std::vector<std::uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<std::uint8_t> ihdr;
    putBe32(ihdr, 3);
    putBe32(ihdr, 2);
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", zdata);
    chunk(out, "IEND", {});
    return out;
}

} // namespace

TEST_CASE("PNG round-trips a frame exactly") {
    const Frame f = pattern(37, 11);
    const auto bytes = png::encode(f);
    std::string error;
    const auto decoded = png::decode(bytes, &error);
    REQUIRE_MESSAGE(decoded, error);
    CHECK(decoded->width == 37);
    CHECK(decoded->height == 11);
    CHECK(decoded->pixels == f.pixels);
}

TEST_CASE("PNG decoder handles filters and RGBA") {
    std::string error;
    const auto decoded = png::decode(filteredRgba(), &error);
    REQUIRE_MESSAGE(decoded, error);
    CHECK(decoded->at(0, 0) == 0xFF0A141Eu);
    CHECK(decoded->at(1, 0) == 0xFF14283Cu);
    CHECK(decoded->at(2, 0) == 0xFF1E3C5Au);
    CHECK(decoded->at(2, 1) == 0xFF1E3C5Au);
}

TEST_CASE("PNG decoder rejects garbage without crashing") {
    std::string error;
    CHECK_FALSE(png::decode({}, &error));
    CHECK_FALSE(png::decode(retroz::test::bytes("not a png at all"), &error));
    auto truncated = png::encode(pattern(8, 8));
    truncated.resize(truncated.size() / 2);
    CHECK_FALSE(png::decode(truncated, &error));
}

TEST_CASE("PNG files are written and read back") {
    retroz::test::TempDir dir;
    const Frame f = pattern(4, 4);
    CHECK(png::write(dir / "sub" / "a.png", f).empty());
    std::string error;
    const auto back = png::read(dir / "sub" / "a.png", &error);
    REQUIRE(back);
    CHECK(back->pixels == f.pixels);
}
