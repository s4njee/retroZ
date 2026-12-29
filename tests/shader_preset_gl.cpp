#include <doctest.h>

#include "TestUtil.h"
#include "platform/Platform.h"
#include "util/Hash.h"
#include "video/Presenter.h"
#include "video/ShaderPreset.h"

#include <SDL3/SDL_stdinc.h>
#include <glad/gl.h>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;
namespace video = retroz::video;

TEST_CASE("slang runs multiple passes at native size then viewport size") {
    // This test is enabled explicitly by the Mesa CI job, which supplies the pinned runtime.
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    const auto source = fs::path(RETROZ_SLANG_TEST_DIR) / "test.slangp";
    video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime));
    const auto loaded = shader.load(source);
    INFO(loaded);
    REQUIRE(loaded.empty());
    REQUIRE(shader.parameters().size() == 1);
    CHECK(shader.parameters()[0].value == 1.0f);

    video::Presenter presenter;
    // Deliberately leave unused rows and columns in the allocation.
    presenter.upload({4, 4, std::vector<std::uint32_t>(16, 0xFFFFFFFFu)});
    presenter.upload({2, 2, {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFF000000u}});
    std::string error;
    const auto output = shader.render(presenter.texture(), 4, 4, 1, 60.0f, false, error);
    INFO(error);
    REQUIRE(error.empty());
    REQUIRE(output.valid());
    const auto frame = shader.readOutput();
    REQUIRE(frame.pixels.size() == 16);
    CHECK(frame.pixels.front() == 0xFFFF0000u);
    CHECK(frame.pixels[3] == 0xFF00FF00u);
    CHECK(frame.pixels[12] == 0xFF0000FFu);
    CHECK(frame.pixels.back() == 0xFF000000u);
    retroz::Fnv1a64 hash;
    for (std::uint32_t pixel : frame.pixels) hash.updateValue(pixel);
    CHECK(hash.hex() == "0866edd025da2e35");
    CHECK(shader.render(presenter.texture(), 7, 7, 1, 60.0f, true, error) == output);
    CHECK(shader.render(presenter.texture(), 4, 4, 1, 60.0f, false, error) == output);

    REQUIRE(shader.setParameter(0, 0.0f).empty());
    retroz::test::TempDir temp;
    const auto dest = temp.path() / "tuned.slangp";
    REQUIRE(video::writeShaderOverride(dest, source, shader.parameters()).empty());
    REQUIRE(shader.load(source, dest).empty());
    CHECK(shader.parameters()[0].loaded == 1.0f);
    CHECK(shader.parameters()[0].value == 0.0f);
    CHECK(glGetError() == GL_NO_ERROR);
    const auto bad = shader.load(source.parent_path() / "failure.slangp");
    CHECK_FALSE(bad.empty());
    CHECK_FALSE(shader.active());
    CHECK(shader.parameters().empty());
}

TEST_CASE("slang starter collection loads and draws with the desktop OpenGL runtime") {
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime));
    video::Presenter presenter;
    presenter.upload({64, 64, std::vector<std::uint32_t>(64 * 64, 0xFF808080u)});
    for (const char* preset :
         {"crt/crt-royale.slangp", "handheld/lcd3x.slangp",
          "edge-smoothing/xbrz/xbrz-freescale.slangp", "edge-smoothing/scalefx/scalefx.slangp"}) {
        const std::string name = preset; // doctest prints a captured const char* as a bool
        CAPTURE(name);
        const auto loaded = shader.load(fs::path(RETROZ_STARTER_SHADER_DIR) / name);
        INFO(loaded);
        REQUIRE(loaded.empty());
        std::string error;
        const auto output = shader.render(presenter.texture(), 192, 192, 1, 60.0f, false, error);
        INFO(error);
        REQUIRE(output.valid());
        const auto frame = shader.readOutput();
        CHECK(std::ranges::any_of(frame.pixels, [](auto p) { return (p & 0xFFFFFFu) != 0; }));
        const auto resized = shader.render(presenter.texture(), 256, 160, 2, 60.0f, false, error);
        INFO(error);
        REQUIRE(error.empty());
        REQUIRE(resized.valid());
        const auto larger = shader.readOutput();
        CHECK(larger.width == 256);
        CHECK(larger.height == 160);
        CHECK(std::ranges::any_of(larger.pixels, [](auto p) { return (p & 0xFFFFFFu) != 0; }));
        CHECK(glGetError() == GL_NO_ERROR);
    }
    REQUIRE(shader.load({}).empty());
    CHECK_FALSE(shader.active());
    CHECK(shader.parameters().empty());
    presenter.draw(64, 64, {0, 0, 64, 64});
    std::uint32_t pixel = 0;
    glReadPixels(32, 32, 1, 1, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, &pixel);
    CHECK((pixel & 0xFFFFFFu) == 0x808080u);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("slang keeps history and feedback frozen across paused GUI draws") {
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime));
    const auto loaded = shader.load(fs::path(RETROZ_SLANG_TEST_DIR) / "history.slangp");
    INFO(loaded);
    REQUIRE(loaded.empty());
    video::Presenter presenter;
    presenter.upload({1, 1, {0xFFFF0000u}});
    std::string error;
    auto draw = [&](std::size_t frame) {
        const auto result = shader.render(presenter.texture(), 4, 4, frame, 60.0f, false, error);
        INFO(error);
        REQUIRE(result.valid());
        return result;
    };
    const auto first = draw(1);
    CHECK(shader.readOutput().pixels.front() == 0xFFFF0000u);
    for (int i = 0; i < 10; ++i)
        CHECK(shader.render(presenter.texture(), 8, 8, 1, 60.0f, true, error) == first);
    presenter.upload({1, 1, {0xFF000000u}});
    draw(2);
    CHECK(shader.readOutput().pixels.front() == 0xFF00FF00u); // original red from frame 1
    draw(3);
    CHECK(shader.readOutput().pixels.front() == 0xFF0000FFu); // prior pass output's green
    CHECK(glGetError() == GL_NO_ERROR);
}

#if defined(_WIN32)
TEST_CASE("the Windows shader module outlives its filter chains") {
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    {
        video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime));
        REQUIRE(shader.load(fs::path(RETROZ_STARTER_SHADER_DIR) / "handheld/lcd3x.slangp").empty());
    }
    CHECK(GetModuleHandleW(L"librashader.dll") != nullptr);
}
#endif
