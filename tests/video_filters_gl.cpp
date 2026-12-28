#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include "GlTestEnv.h"
#include "platform/Platform.h"
#include "video/Filters.h"
#include "video/GlProgram.h"
#include "video/Presenter.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace video = retroz::video;

namespace retroz::test {
SDL_Window* gGlWindow = nullptr;
SDL_GLContext gGlContext = nullptr;
} // namespace retroz::test

namespace {

std::vector<std::uint32_t> readTexture(const video::TextureView& texture) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(texture.width) *
                                      static_cast<std::size_t>(texture.height));
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels.data());
    return pixels;
}

constexpr std::uint32_t kWhite = 0xFFFFFFFFu;
constexpr std::uint32_t kBlack = 0xFF000000u;

} // namespace

TEST_CASE(
    "all video filters draw the same pixel layout with native handheld and console dimensions") {
    video::Presenter presenter;
    video::FilterPipeline pipeline;
    REQUIRE(presenter.ok());
    constexpr std::array filters{
        video::Filter::Sai,  video::Filter::SuperEagle, video::Filter::SuperSai,
        video::Filter::Hq2x, video::Filter::Hq3x,       video::Filter::Hq4x,
        video::Filter::Ntsc,
    };
    constexpr std::array expectedScales{2, 2, 2, 2, 3, 4, 2};
    constexpr std::array sizes{std::pair{160u, 144u}, std::pair{240u, 160u}, std::pair{256u, 224u},
                               std::pair{512u, 448u}};
    for (const auto& [width, height] : sizes) {
        auto pixels = std::vector<std::uint32_t>(static_cast<std::size_t>(width) * height, kWhite);
        std::fill_n(pixels.begin(), static_cast<std::size_t>(width) * (height / 2), kBlack);
        presenter.upload({width, height, std::move(pixels)});
        for (std::size_t i = 0; i < filters.size(); ++i) {
            CAPTURE(width);
            CAPTURE(height);
            CAPTURE(i);
            const auto result = pipeline.apply(presenter.texture(), {.filter = filters[i]});
            REQUIRE_FALSE(result.failed);
            REQUIRE(result.image.valid());
            CHECK(result.image.height == static_cast<int>(height) * expectedScales[i]);
            const int expectedWidth = filters[i] == video::Filter::Ntsc
                                          ? static_cast<int>(((width + 1) / 3 + 1) * 7)
                                          : static_cast<int>(width) * expectedScales[i];
            CHECK(result.image.width == expectedWidth);
            if (filters[i] != video::Filter::Ntsc) {
                const auto filtered = readTexture(result.image);
                CHECK(filtered.front() == kBlack);
                CHECK(filtered.back() == kWhite);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        }
    }
}

TEST_CASE("each scanline strength darkens alternate rows and HQx can chain a color pass") {
    video::Presenter presenter;
    video::FilterPipeline pipeline;
    presenter.upload({2, 2, {kWhite, kWhite, kWhite, kWhite}});
    const auto source = presenter.texture();
    for (const auto& [scan, shade] : {std::pair{video::Scanlines::Quarter, 0xFFBFBFBFu},
                                      std::pair{video::Scanlines::Half, 0xFF808080u},
                                      std::pair{video::Scanlines::Full, kBlack}}) {
        const auto result = pipeline.apply(source, {.scanlines = scan});
        REQUIRE_FALSE(result.failed);
        CHECK(result.image.height == 4);
        const auto pixels = readTexture(result.image);
        CHECK(pixels == std::vector<std::uint32_t>{kWhite, kWhite, shade, shade, kWhite, kWhite,
                                                   shade, shade});
    }

    presenter.upload({1, 1, {0xFFFF0000u}});
    const auto gray =
        pipeline.apply(presenter.texture(), {.filter = video::Filter::Hq4x, .grayscale = true});
    REQUIRE_FALSE(gray.failed);
    CHECK(gray.image.width == 4);
    const auto pixels = readTexture(gray.image);
    REQUIRE(pixels.size() == 16);
    CHECK(std::ranges::all_of(pixels, [](auto color) { return color == 0xFF4C4C4Cu; }));
}

TEST_CASE("final scaling supports bilinear interpolation without sampling old texture borders") {
    video::Presenter presenter;
    presenter.upload({2, 1, {kBlack, kWhite}});
    const video::Rect viewport{0, 0, 64, 64};
    std::array<std::uint8_t, 4> color{};
    const auto redAt = [&](int x) {
        glReadPixels(x, 31, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, color.data());
        return color[0];
    };

    presenter.draw(64, 64, viewport, presenter.texture(), false);
    CHECK(redAt(31) == 0);
    presenter.draw(64, 64, viewport, presenter.texture(), true);
    CHECK(redAt(31) > 120);
    CHECK(redAt(31) < 135);

    presenter.upload({1, 1, {kBlack}});
    presenter.draw(64, 64, viewport, presenter.texture(), true);
    CHECK(redAt(63) == 0);
}

TEST_CASE("final rotation draws scanlines in the arcade frame's original orientation") {
    video::Presenter presenter;
    video::FilterPipeline pipeline;
    presenter.upload({4, 2, std::vector<std::uint32_t>(8, kWhite)});
    const auto filtered =
        pipeline.apply(presenter.texture(), {.scanlines = video::Scanlines::Full});
    REQUIRE_FALSE(filtered.failed);
    REQUIRE(filtered.image.valid());
    const video::Frame raw{static_cast<unsigned>(filtered.image.width),
                           static_cast<unsigned>(filtered.image.height),
                           readTexture(filtered.image)};
    const video::Rect viewport{0, 0, 64, 64};
    const auto readViewport = [] {
        std::array<std::uint32_t, 64 * 64> result{};
        glReadPixels(0, 0, 64, 64, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, result.data());
        return result;
    };
    video::Presenter reference;
    for (unsigned turns = 1; turns <= 3; ++turns) {
        CAPTURE(turns);
        video::Frame rotated;
        video::rotateFrame(raw, turns, rotated);
        reference.upload(rotated);
        reference.draw(64, 64, viewport);
        const auto expected = readViewport();
        presenter.draw(64, 64, viewport, filtered.image, false, turns);
        CHECK(readViewport() == expected);
    }
}

TEST_CASE("NTSC shader matches the original 16-bit blitter's kernel arithmetic") {
    video::Presenter presenter;
    video::FilterPipeline pipeline;
    // RGB colors are on exact RGB565 levels, so the CPU and GPU select the same kernels.
    presenter.upload({4, 1, {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, kWhite}});
    const auto result = pipeline.apply(presenter.texture(), {.filter = video::Filter::Ntsc});
    REQUIRE_FALSE(result.failed);
    const auto pixels = readTexture(result.image);
    // First seven packed samples from ZSNES 1.51's 16-bit NTSC blitter at phase zero.
    constexpr std::array expected{0x1000u, 0x1000u, 0x1000u, 0x2021u, 0x41A7u, 0x6B6Eu, 0x6C31u};

    const auto expand = [](unsigned rgb565) {
        const auto channel = [](unsigned bits, double max) {
            return static_cast<std::uint32_t>(std::lround(bits * 255.0 / max));
        };
        return 0xFF000000u | (channel(rgb565 >> 11u, 31.0) << 16u) |
               (channel((rgb565 >> 5u) & 63u, 63.0) << 8u) | channel(rgb565 & 31u, 31.0);
    };
    // Fixed-point-to-UNORM conversion can differ by one 8-bit level across GL drivers.
    const auto nearColor = [](std::uint32_t actual, std::uint32_t wanted) {
        for (unsigned shift : {0u, 8u, 16u}) {
            const auto a = static_cast<int>((actual >> shift) & 255u);
            const auto b = static_cast<int>((wanted >> shift) & 255u);
            if (std::abs(a - b) > 1) return false;
        }
        return true;
    };
    for (std::size_t x = 0; x < expected.size(); ++x) {
        CHECK(nearColor(pixels[x], expand(expected[x])));
        const unsigned dark = expected[x] - ((expected[x] >> 2u) & 0x39E7u);
        CHECK(nearColor(pixels[static_cast<std::size_t>(result.image.width) + x], expand(dark)));
    }
}

TEST_CASE("a failed shader or target leaves the source usable") {
    video::Presenter presenter;
    video::FilterPipeline pipeline;
    presenter.upload({1, 1, {kWhite}});
    GLint maxTexture = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    auto source = presenter.texture();
    source.width = maxTexture / 2 + 1;
    const auto fallback = pipeline.apply(source, {.filter = video::Filter::Sai});
    CHECK(fallback.failed);
    CHECK(fallback.image == source);

    CHECK(video::buildProgram("test invalid shader", "void main() { gl_Position = vec4(0); }",
                              "invalid fragment source") == 0);
    const auto result = pipeline.apply(presenter.texture(), {.filter = video::Filter::Sai});
    REQUIRE_FALSE(result.failed);
    CHECK(readTexture(result.image) == std::vector<std::uint32_t>(4, kWhite));
    CHECK(glGetError() == GL_NO_ERROR);
}

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "Skipping OpenGL tests: %s\n", SDL_GetError());
        return 77;
    }
    constexpr bool mac = retroz::platform::currentOs() == retroz::platform::Os::MacOS;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, mac ? 4 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, mac ? 1 : 3);
    if (mac) SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_Window* window =
        SDL_CreateWindow("retroZ shader tests", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    int result = 77;
    const int version = context ? gladLoadGL([](const char* name) {
        return reinterpret_cast<GLADapiproc>(SDL_GL_GetProcAddress(name));
    })
                                : 0;
    // Windows without a GPU driver gives OpenGL 1.1 when asked for 3.3: skip, as without GL.
    if (version != 0 && GLAD_VERSION_MAJOR(version) * 10 + GLAD_VERSION_MINOR(version) < 33) {
        std::fprintf(stderr, "Skipping OpenGL tests: only OpenGL %d.%d is available\n",
                     GLAD_VERSION_MAJOR(version), GLAD_VERSION_MINOR(version));
    } else if (version != 0) {
        retroz::test::gGlWindow = window;
        retroz::test::gGlContext = context;
        result = doctest::Context(argc, argv).run();
    } else {
        std::fprintf(stderr, "Skipping OpenGL tests: %s\n", SDL_GetError());
    }
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
