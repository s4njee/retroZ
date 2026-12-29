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
#include <SDL3/SDL_video.h>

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

TEST_CASE("a GL core presents successive shared frames") {
    HwGame g;
    SUBCASE("core profile") {}
    SUBCASE("compatibility profile") {
        if (!g.hw.supports(RETRO_HW_CONTEXT_OPENGL, 0, 0)) return;
        REQUIRE(retroz::file::writeAtomic(g.rom, retroz::test::bytes("compat")).empty());
    }
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, g.rom).empty());
    auto* window = retroz::test::gGlWindow;
    int width = 0, height = 0;
    REQUIRE(SDL_GetWindowSizeInPixels(window, &width, &height));
    video::Presenter presenter;
    for (int i = 0; i < 4; ++i) {
        g.session.runFrame();
        REQUIRE(g.session.takeFrameUpdated());
        const auto texture = g.hw.texture();
        REQUIRE(texture.id != 0);
        presenter.draw(width, height, {0, 0, width, height}, texture, false);
        REQUIRE(SDL_GL_SwapWindow(window));
    }
    const auto& frame = g.session.frame();
    REQUIRE(frame.width == 320);
    REQUIRE(frame.height == 240);
    CHECK(frame.at(10, 10) == kGreen);
    CHECK(frame.at(10, 230) == kRed);
    CHECK(glGetError() == GL_NO_ERROR);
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

namespace {

// A computer without Vulkan, or where the core can't start it although retroZ could.
struct NoVulkanHost final : emu::HwRenderHost {
    video::HwRenderer& gl;
    bool listed;
    int tries = 0;
    NoVulkanHost(video::HwRenderer& renderer, bool vulkanListed)
        : gl(renderer), listed(vulkanListed) {}
    bool supports(retro_hw_context_type type, unsigned major, unsigned minor) const override {
        return type == RETRO_HW_CONTEXT_VULKAN ? listed : gl.supports(type, major, minor);
    }
    bool create(const retro_hw_render_callback& request, unsigned w, unsigned h) override {
        if (request.context_type != RETRO_HW_CONTEXT_VULKAN) return gl.create(request, w, h);
        ++tries;
        return false;
    }
    void destroy() override { gl.destroy(); }
    void resize(unsigned w, unsigned h) override { gl.resize(w, h); }
    void makeCoreCurrent() override { gl.makeCoreCurrent(); }
    void makeFrontendCurrent() override { gl.makeFrontendCurrent(); }
    std::uintptr_t framebuffer() const override { return gl.framebuffer(); }
    retro_proc_address_t procAddress(const char* symbol) const override {
        return gl.procAddress(symbol);
    }
    void frameReady(unsigned w, unsigned h, unsigned turns) override { gl.frameReady(w, h, turns); }
    bool read(video::Frame& out) override { return gl.read(out); }
};

} // namespace

TEST_CASE("a core that can draw with either honors the renderer choice") {
    HwGame g;
    NoVulkanHost without(g.hw, false);
    g.session.setHwRenderHost(&without);
    REQUIRE(g.session.load(RETROZ_PREFERREDCORE_PATH, g.rom).empty());
    CHECK(without.tries == 0);
    CHECK(g.session.options().find("retroz_renderer") == nullptr);
    g.session.runFrame();
    REQUIRE(g.session.takeFrameUpdated());
    CHECK(g.session.frame().at(10, 10) == kGreen);
    g.session.unload();

    NoVulkanHost failing(g.hw, true);
    g.session.setHwRenderHost(&failing);
    if (retroz::platform::currentOs() == retroz::platform::Os::Windows) {
        REQUIRE(g.session.load(RETROZ_PREFERREDCORE_PATH, g.rom).empty());
        CHECK(failing.tries == 0);
        g.session.unload();
    }
    g.session.setOptionOverride("retroz_renderer", "vulkan");
    const auto error = g.session.load(RETROZ_PREFERREDCORE_PATH, g.rom);
    CHECK(failing.tries == 1);
    CHECK(error.find("could not start Vulkan") != std::string::npos);
    g.session.setOptionOverride("retroz_renderer", "opengl");
    REQUIRE(g.session.load(RETROZ_PREFERREDCORE_PATH, g.rom).empty());
    CHECK(failing.tries == 1);
    g.session.unload();
}

namespace {

// The Vulkan test core, where this computer has a Vulkan that retroZ can use.
struct VulkanGame {
    TempDir dir;
    std::filesystem::path rom = dir / "scene.rzvk";
    video::HwRenderer hw{retroz::test::gGlWindow, retroz::test::gGlContext};
    emu::Session session{{dir / "saves", dir / "system", dir / "tmp"}};
    VulkanGame() {
        REQUIRE(retroz::file::writeAtomic(rom, retroz::test::bytes("vk")).empty());
        session.setHwRenderHost(&hw);
    }
    // Whether the core is running; if this computer has no Vulkan, checks that it is refused.
    bool start(const char* core = RETROZ_VKCORE_PATH) {
        const auto error = session.load(core, rom);
        const bool available = hw.supports(RETRO_HW_CONTEXT_VULKAN, 1, 0);
        CHECK(error.empty() == available);
        if (!available) MESSAGE("no Vulkan here: the Vulkan tests are skipped");
        return available && error.empty();
    }
    std::uint8_t ram(std::size_t i) const { return session.memory(RETRO_MEMORY_SYSTEM_RAM)[i]; }
};

} // namespace

TEST_CASE("a Vulkan core's picture reaches OpenGL, the right way up and up to date") {
    VulkanGame g;
    if (!g.start()) return;
    CHECK(g.session.hardwareRendered());
    // The core keeps the GPU busy, so reading too early would show an older frame's number.
    for (std::uint32_t i = 1; i <= 60; ++i) {
        g.session.runFrame();
        REQUIRE(g.session.takeFrameUpdated());
        const auto& frame = g.session.frame();
        REQUIRE(frame.width == 320);
        REQUIRE(frame.height == 240);
        CHECK(frame.at(10, 10) == kGreen);
        CHECK(frame.at(310, 10) == kBlue);
        CHECK(frame.at(310, 230) == kRed);
        REQUIRE(frame.at(10, 230) == (0xFF000000u | i << 16));
    }
    CHECK(g.ram(1) == 1);
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("a Vulkan core can make its device through the first negotiation interface") {
    VulkanGame g;
    if (!g.start(RETROZ_VKCORE1_PATH)) return;
    for (std::uint32_t i = 1; i <= 10; ++i) {
        g.session.runFrame();
        REQUIRE(g.session.takeFrameUpdated());
        const auto& frame = g.session.frame();
        CHECK(frame.at(10, 10) == kGreen);
        CHECK(frame.at(310, 10) == kBlue);
        REQUIRE(frame.at(10, 230) == (0xFF000000u | i << 16));
    }
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("a Vulkan core's frame turns with SET_ROTATION") {
    VulkanGame g;
    if (!g.start()) return;
    for (unsigned turns : {1u, 2u, 3u, 0u}) {
        CAPTURE(turns);
        REQUIRE(g.session.onEnvironment(RETRO_ENVIRONMENT_SET_ROTATION, &turns));
        g.session.runFrame();
        const video::Frame turned = g.session.frame();
        video::Frame upright;
        video::rotateFrame(turned, (4 - turns) % 4, upright);
        REQUIRE(upright.width == 320);
        CHECK(upright.at(310, 10) == kBlue);
        CHECK(upright.at(10, 10) == kGreen);
        CHECK(upright.at(310, 230) == kRed);
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("a Vulkan core's picture can change size while it runs") {
    VulkanGame g;
    if (!g.start()) return;
    // Fill the ring so a resize also replaces textures that OpenGL already used.
    for (unsigned i = 0; i < 6; ++i) {
        g.session.runFrame();
        REQUIRE(g.session.frame().width == 320);
    }
    struct WindowSize {
        SDL_Window* window;
        int width = 0, height = 0;
        ~WindowSize() {
            SDL_SetWindowSize(window, width, height);
            SDL_SyncWindow(window);
        }
    } window{retroz::test::gGlWindow};
    REQUIRE(SDL_GetWindowSize(window.window, &window.width, &window.height));
    REQUIRE(SDL_SetWindowSize(window.window, window.width + 122, window.height + 74));
    REQUIRE(SDL_SyncWindow(window.window));
    int resizedWidth = 0, resizedHeight = 0;
    REQUIRE(SDL_GetWindowSize(window.window, &resizedWidth, &resizedHeight));
    CHECK(resizedWidth == window.width + 122);
    CHECK(resizedHeight == window.height + 74);
    g.session.reset(); // the core doubles its picture
    for (std::uint32_t i = 7; i <= 12; ++i) {
        g.session.runFrame();
        CHECK(g.ram(1) == 1); // in the same context
        const auto& frame = g.session.frame();
        REQUIRE(frame.width == 640);
        REQUIRE(frame.height == 480);
        CHECK(frame.at(630, 10) == kBlue);
        CHECK(frame.at(630, 470) == kRed);
        CHECK(frame.at(10, 470) == (0xFF000000u | i << 16));
    }
    // An OpenGL core loads afterwards in the same session.
    const auto gl = g.dir / "scene.rzgl";
    REQUIRE(retroz::file::writeAtomic(gl, retroz::test::bytes("gl")).empty());
    REQUIRE(g.session.load(RETROZ_GLCORE_PATH, gl).empty());
    g.session.runFrame();
    CHECK(g.session.frame().at(10, 230) == kRed);
    CHECK(glGetError() == GL_NO_ERROR);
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
