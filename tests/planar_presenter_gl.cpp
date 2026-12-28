#include "GlTestEnv.h"
#include "video/PlanarPresenter.h"

#include <doctest.h>
#include <glad/gl.h>

#include <array>
#include <cstdlib>
#include <utility>
#include <vector>

namespace video = retroz::video;

namespace {

struct Yuv {
    std::uint8_t y, u, v;
};

// Draws a picture of one color, 6x4, to 3x2 at (1, 1) of an 8x8 buffer; returns the buffer.
std::vector<std::array<std::uint8_t, 4>> drawn(Yuv color, bool full, bool hd) {
    const std::vector<std::uint8_t> y(24, color.y), u(6, color.u), v(6, color.v);
    GLuint texture = 0, target = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &target);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    std::vector<std::array<std::uint8_t, 4>> out(64);
    {
        const video::PlanarPresenter presenter;
        video::PlanarImage image;
        image.upload({6, 4, {y.data(), u.data(), v.data()}, full, hd});
        const video::PlanarImage moved = std::move(image);
        presenter.draw(8, {1, 1, 3, 2}, moved);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, 8, 8, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &target);
    glDeleteTextures(1, &texture);
    CHECK(glGetError() == GL_NO_ERROR);
    return out;
}

void checkColor(Yuv color, bool full, bool hd, int r, int g, int b) {
    // Row 1 from the top is row 6 from the bottom.
    const auto pixel = drawn(color, full, hd)[6 * 8 + 1];
    CAPTURE(int(pixel[0]));
    CAPTURE(int(pixel[1]));
    CAPTURE(int(pixel[2]));
    CHECK(std::abs(pixel[0] - r) <= 2);
    CHECK(std::abs(pixel[1] - g) <= 2);
    CHECK(std::abs(pixel[2] - b) <= 2);
}

} // namespace

TEST_CASE("video colors: SD and HD, video and full range") {
    checkColor({16, 128, 128}, false, false, 0, 0, 0);
    checkColor({235, 128, 128}, false, true, 255, 255, 255);
    checkColor({81, 90, 240}, false, false, 255, 0, 0);
    checkColor({145, 54, 34}, false, false, 0, 255, 0);
    checkColor({41, 240, 110}, false, false, 0, 0, 255);
    checkColor({63, 102, 240}, false, true, 255, 0, 0);
    checkColor({173, 42, 26}, false, true, 0, 255, 0);
    checkColor({76, 85, 255}, true, false, 255, 0, 0);
}

TEST_CASE("a video is drawn in its place only") {
    const auto pixels = drawn({235, 128, 128}, false, false);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const bool inside = x >= 1 && x < 4 && (7 - y) >= 1 && (7 - y) < 3;
            CAPTURE(x);
            CAPTURE(y);
            CHECK(pixels[static_cast<std::size_t>(y * 8 + x)][3] == (inside ? 255 : 0));
        }
    }
}
