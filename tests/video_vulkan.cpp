#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include "TestUtil.h"
#include "platform/Platform.h"
#include "platform/SharedSurface.h"
#include "video/ShaderPreset.h"
#include "video/VulkanPost.h"
#include "video/VulkanPresenter.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>

namespace video = retroz::video;
namespace fs = std::filesystem;
using Layer = video::VulkanPresenter::Layer;

namespace {

video::VulkanPresenter* presenter = nullptr;
video::VulkanPost* post = nullptr;
constexpr std::uint32_t kBlack = 0xFF000000u;
constexpr std::uint32_t kWhite = 0xFFFFFFFFu;

video::Frame present(const video::Frame& source, Layer layer, int width, int height,
                     unsigned rotation = 0, bool linear = false) {
    const video::Rect area{0, 0, width, height};
    REQUIRE(presenter->clear());
    REQUIRE(presenter->upload(layer, source));
    REQUIRE(presenter->draw(layer, area, false, linear, rotation));
    auto output = presenter->read(&area);
    // Compare the displayed RGB values, including on opaque swapchains.
    for (auto& pixel : output.pixels) pixel |= 0xFF000000u;
    return output;
}

int unavailable(const char* error) {
    std::fprintf(stderr, "Vulkan tests unavailable: %s\n", error);
    return SDL_getenv("VK_DRIVER_FILES") ? 1 : 77;
}

} // namespace

namespace retroz::test {

video::Frame presentGolden(const video::Frame& frame) {
    return present(frame, Layer::Gui, static_cast<int>(frame.width),
                   static_cast<int>(frame.height));
}

} // namespace retroz::test

TEST_CASE("Vulkan filters preserve layout and chain color passes at native game sizes") {
    constexpr std::array filters{
        video::Filter::Sai,  video::Filter::SuperEagle, video::Filter::SuperSai,
        video::Filter::Hq2x, video::Filter::Hq3x,       video::Filter::Hq4x,
        video::Filter::Ntsc,
    };
    constexpr std::array scales{2u, 2u, 2u, 2u, 3u, 4u, 2u};
    for (const auto& [width, height] : {std::pair{160u, 144u}, std::pair{240u, 160u},
                                        std::pair{256u, 224u}, std::pair{512u, 448u}}) {
        video::Frame source{width, height, std::vector<std::uint32_t>(width * height, kWhite)};
        std::fill_n(source.pixels.begin(), width * (height / 2), kBlack);
        for (std::size_t i = 0; i < filters.size(); ++i) {
            CAPTURE(width);
            CAPTURE(height);
            CAPTURE(i);
            const auto output = post->filter(source, {.filter = filters[i]}, 0);
            REQUIRE_FALSE(output.pixels.empty());
            CHECK(output.height == height * scales[i]);
            CHECK(output.width == (filters[i] == video::Filter::Ntsc ? ((width + 1) / 3 + 1) * 7
                                                                     : width * scales[i]));
            if (filters[i] != video::Filter::Ntsc) {
                CHECK(output.pixels.front() == kBlack);
                CHECK(output.pixels.back() == kWhite);
            }
        }
    }
    const video::Frame white{2, 2, {kWhite, kWhite, kWhite, kWhite}};
    for (const auto& [strength, shade] : {std::pair{video::Scanlines::Quarter, 0xFFBFBFBFu},
                                          std::pair{video::Scanlines::Half, 0xFF808080u},
                                          std::pair{video::Scanlines::Full, kBlack}}) {
        const auto output = post->filter(white, {.scanlines = strength}, 0);
        CHECK(output.pixels == std::vector<std::uint32_t>{kWhite, kWhite, shade, shade, kWhite,
                                                          kWhite, shade, shade});
    }
    const auto gray =
        post->filter({1, 1, {0xFFFF0000u}}, {.filter = video::Filter::Hq4x, .grayscale = true}, 0);
    CHECK(gray.pixels == std::vector<std::uint32_t>(16, 0xFF4C4C4Cu));
}

TEST_CASE("Vulkan present rotates arcade frames and supports linear scaling") {
    const video::Frame input{
        2, 3, {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, kWhite, kBlack, 0xFFFFFF00u}};
    for (unsigned turns = 1; turns <= 3; ++turns) {
        CAPTURE(turns);
        video::Frame rotated;
        video::rotateFrame(input, turns, rotated);
        const auto actual = present(input, Layer::Game, static_cast<int>(rotated.width),
                                    static_cast<int>(rotated.height), turns);
        CHECK(actual.pixels == rotated.pixels);
    }
    const video::Frame blackWhite{2, 1, {kBlack, kWhite}};
    const auto nearest = present(blackWhite, Layer::Game, 64, 1);
    const auto linear = present(blackWhite, Layer::Game, 64, 1, 0, true);
    REQUIRE(nearest.pixels.size() == 64);
    REQUIRE(linear.pixels.size() == 64);
    CHECK(nearest.pixels[31] == kBlack);
    CHECK((linear.pixels[31] & 255u) > 120);
    CHECK((linear.pixels[31] & 255u) < 135);
}

TEST_CASE("Vulkan Slang renders a multipass preset and restores tuned parameters") {
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime), post);
    const auto source = fs::path(RETROZ_SLANG_TEST_DIR) / "test.slangp";
    const auto loaded = shader.load(source);
    INFO(loaded);
    REQUIRE(loaded.empty());
    REQUIRE(shader.parameters().size() == 1);
    CHECK(shader.parameters()[0].value == 1.0f);
    const video::Frame input{2, 2, {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, kBlack}};
    std::string error;
    const auto output = shader.render(input, 4, 4, 1, 60.0f, false, error);
    INFO(error);
    REQUIRE(error.empty());
    REQUIRE(output.pixels.size() == 16);
    CHECK(output.pixels.front() == input.pixels[0]);
    CHECK(output.pixels[3] == input.pixels[1]);
    CHECK(output.pixels[12] == input.pixels[2]);
    CHECK(output.pixels.back() == input.pixels[3]);
    CHECK(shader.render(input, 7, 7, 1, 60.0f, true, error).width == 4);
    REQUIRE(shader.setParameter(0, 0.0f).empty());
    retroz::test::TempDir temp;
    const auto overlay = temp.path() / "tuned.slangp";
    REQUIRE(video::writeShaderOverride(overlay, source, shader.parameters()).empty());
    REQUIRE(shader.load(source, overlay).empty());
    CHECK(shader.parameters()[0].loaded == 1.0f);
    CHECK(shader.parameters()[0].value == 0.0f);
}

int main(int argc, char** argv) {
    if (retroz::platform::currentOs() == retroz::platform::Os::MacOS &&
        !SDL_GetHint(SDL_HINT_VULKAN_LIBRARY)) {
        for (const auto& library : retroz::platform::vulkanLibraries()) {
            if (!fs::is_regular_file(library)) continue;
            SDL_SetHint(SDL_HINT_VULKAN_LIBRARY, retroz::platform::pathToUtf8(library).c_str());
            break;
        }
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) return unavailable(SDL_GetError());
    int result = 0;
    {
        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("retroZ Vulkan tests", 1600, 1000,
                             SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN),
            SDL_DestroyWindow);
        if (!window) {
            result = unavailable(SDL_GetError());
        } else {
            video::VulkanPresenter windowPresenter(window.get());
            if (!windowPresenter.ok()) {
                result = unavailable(SDL_GetError());
            } else {
                video::VulkanPost effects(windowPresenter.renderer());
                if (!effects.ok()) {
                    result = 1;
                } else {
                    presenter = &windowPresenter;
                    post = &effects;
                    result = doctest::Context(argc, argv).run();
                }
            }
        }
    }
    SDL_Quit();
    return result;
}
