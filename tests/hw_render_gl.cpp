// Hardware-rendering cores (M7): the in-tree GL test core through Session and HwRenderer.
#include "GlTestEnv.h"
#include "TestUtil.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "video/Filters.h"
#include "video/HwRenderer.h"
#include "video/Presenter.h"
#include "video/ShaderPreset.h"

#include <SDL3/SDL_stdinc.h>

#include <doctest.h>
#include <glad/gl.h>

namespace emu = retroz::emu;
namespace video = retroz::video;
using retroz::test::TempDir;

namespace {

constexpr std::uint32_t kRed = 0xFFFF0000u;
constexpr std::uint32_t kGreen = 0xFF00FF00u;
constexpr std::uint32_t kBlue = 0xFF0000FFu;

struct HwGame {
    TempDir dir;
    std::filesystem::path rom = dir / "scene.rzgl";
    video::HwRenderer hw{retroz::test::gGlWindow, retroz::test::gGlContext};
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    HwGame() {
        REQUIRE(retroz::file::writeAtomic(rom, retroz::test::bytes("gl")).empty());
        session.setHwRenderHost(&hw);
    }
    std::uint8_t ram(std::size_t i) const { return session.memory(RETRO_MEMORY_SYSTEM_RAM)[i]; }
};

} // namespace

TEST_CASE("a GL core renders into retroZ's framebuffer, the right way up") {
    HwGame g;
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    CHECK(g.session.hardwareRendered());
    g.session.runFrame();
    CHECK(g.ram(1) == 1); // context_reset ran once
    REQUIRE(g.session.takeFrameUpdated());
    CHECK(g.session.hardwareFrame());
    const auto& frame = g.session.frame(); // read back from the GPU
    REQUIRE(frame.width == 320);
    REQUIRE(frame.height == 240);
    CHECK(frame.at(10, 10) == kGreen); // top
    CHECK(frame.at(10, 230) == kRed);  // bottom: the core drew it at its bottom-left origin
    CHECK(frame.at(319, 119) == kGreen);
    CHECK(frame.at(319, 120) == kRed);
    CHECK(glGetError() == GL_NO_ERROR); // retroZ's own context is current and clean
}

TEST_CASE("a GL core's frame turns with SET_ROTATION, as a software one does") {
    HwGame g;
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    g.session.runFrame();
    const video::Frame upright = g.session.frame();
    CHECK(upright.at(310, 10) == kBlue); // the core's top right corner
    for (unsigned turns : {1u, 2u, 3u, 0u}) {
        CAPTURE(turns);
        REQUIRE(g.session.onEnvironment(RETRO_ENVIRONMENT_SET_ROTATION, &turns));
        g.session.runFrame();
        video::Frame expected;
        video::rotateFrame(upright, turns, expected);
        CHECK(g.session.frameSize() == std::pair{expected.width, expected.height});
        const auto texture = g.hw.texture();
        CHECK(texture.width == static_cast<int>(expected.width));
        CHECK(texture.height == static_cast<int>(expected.height));
        const auto& frame = g.session.frame();
        REQUIRE(frame.width == expected.width);
        REQUIRE(frame.height == expected.height);
        CHECK(frame.pixels == expected.pixels);
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("retroZ drawing between frames doesn't disturb the core's GL state") {
    HwGame g;
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    video::Presenter presenter;
    video::FilterPipeline filters;
    for (int i = 0; i < 4; ++i) {
        g.session.runFrame();
        // What App does each frame: filter the core's picture and draw it, then the GUI.
        const auto filtered = filters.apply(g.hw.texture(), {.filter = video::Filter::Hq2x});
        presenter.draw(64, 64, {0, 0, 64, 64}, filtered.image, true);
        presenter.upload({2, 2, {0xFF123456u, 0xFF123456u, 0xFF123456u, 0xFF123456u}});
        presenter.draw(64, 64, {0, 0, 64, 64});
    }
    // The core's clear color (green) survived retroZ clearing to black in its own context.
    CHECK(g.session.frame().at(10, 10) == kGreen);
    CHECK(g.session.frame().at(10, 230) == kRed);
    const auto texture = g.hw.texture();
    CHECK(texture.width == 320);
    CHECK(texture.height == 240);
}

TEST_CASE("savestates and unloading run in the core's context") {
    HwGame g;
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    g.session.runFrame();
    std::vector<std::uint8_t> state;
    REQUIRE(g.session.serializeState(state).empty());
    g.session.runFrame();
    g.session.runFrame();
    REQUIRE(g.session.unserializeState(state, false).empty());
    g.session.runFrame();
    CHECK(g.ram(0) == 2); // the frame counter came back from the state
    g.session.unload();
    CHECK_FALSE(g.session.hardwareRendered());
    // A software core loads afterwards in the same session, with retroZ's context current.
    const auto soft = g.dir / "soft.rztest";
    REQUIRE(retroz::file::writeAtomic(soft, retroz::test::bytes("x")).empty());
    REQUIRE(g.session.load(RETROZ_TESTCORE_PATH, soft).empty());
    CHECK_FALSE(g.session.hardwareRendered());
    g.session.runFrame();
    CHECK(g.session.frame().width > 0);
}

TEST_CASE("without a GL host, a GL-only core fails to load instead of crashing") {
    TempDir dir;
    const auto rom = dir / "scene.rzgl";
    REQUIRE(retroz::file::writeAtomic(rom, retroz::test::bytes("gl")).empty());
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    CHECK_FALSE(session.load(RETROZ_GLCORE_PATH, rom).empty());
    CHECK_FALSE(session.loaded());
}

TEST_CASE("slang draws the hardware core's resolved texture with its original orientation") {
    const char* runtime = SDL_getenv("RETROZ_TEST_LIBRASHADER_DIR");
    if (!runtime || !*runtime) return;
    HwGame g;
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    video::ShaderPreset shader(retroz::platform::pathFromUtf8(runtime));
    const auto loaded = shader.load(std::filesystem::path(RETROZ_SLANG_TEST_DIR) / "test.slangp");
    INFO(loaded);
    REQUIRE(loaded.empty());
    for (std::size_t i = 1; i <= 2; ++i) {
        g.session.runFrame();
        REQUIRE(g.session.hardwareFrame());
        std::string error;
        CHECK(shader.render(g.hw.texture(), 32, 24, i, 60.0f, false, error).valid());
        INFO(error);
        REQUIRE(error.empty());
        const auto image = shader.readOutput();
        REQUIRE(image.width == 32);
        CHECK(image.at(10, 2) == kGreen);
        CHECK(image.at(10, 20) == kRed);
        CHECK(glGetError() == GL_NO_ERROR);
    }
}
