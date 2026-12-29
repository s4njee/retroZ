// The theme seam: what the GUI asks a theme to draw, and labels versus verbatim data.
#include "GuiTestHost.h"
#include "TestUtil.h"
#include "app/Version.h"
#include "gui/DisplayList.h"
#include "gui/RasterTheme.h"
#include "gui/Theme.h"
#include "gui/Themes.h"
#include "platform/Platform.h"

#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

namespace gui = retroz::gui;
using gui::GuiText;
using gui::Ink;
using gui::WindowId;
using retroz::test::GuiHarness;

namespace {

struct DrawnText {
    std::string text;
    bool label = false;
    Ink ink = Ink::Label;
};

struct Record {
    std::vector<std::string> windows; // titles, back to front
    std::vector<DrawnText> texts;
    int menuBars = 0;
    int pointers = 0;
    int prompts = 0;
    std::vector<std::string> messages;
    std::vector<int> buttons; // ButtonTone of each button

    const DrawnText* find(std::string_view text) const {
        const auto it = std::ranges::find(texts, text, &DrawnText::text);
        return it == texts.end() ? nullptr : &*it;
    }
};

class RecordingPainter final : public gui::Painter {
public:
    RecordingPainter(Record& r, const gui::WindowStyle& s) : Painter(s), r_(r) {}

protected:
    void drawText(int, int, GuiText s, Ink ink, const gui::TextOptions&) override {
        r_.texts.push_back({std::string(s.view()), s.isLabel(), ink});
    }
    void drawMarker(int, int, int, int) override {}
    void drawCursorBar(int, int, int, int) override {}
    void drawButton(int, int, int, int, GuiText label, bool, gui::ButtonTone tone, int,
                    int) override {
        r_.texts.push_back({std::string(label.view()), label.isLabel(), Ink::Label});
        r_.buttons.push_back(static_cast<int>(tone));
    }
    void drawCheckbox(int, int, bool, GuiText label, int, bool) override {
        r_.texts.push_back({std::string(label.view()), label.isLabel(), Ink::Label});
    }
    void drawRadio(int, int, bool, GuiText label, int, bool) override {
        r_.texts.push_back({std::string(label.view()), label.isLabel(), Ink::Label});
    }
    void drawSlider(int, int, int, int, GuiText) override {}
    void drawSunkenBox(int, int, int, int, bool, bool) override {}
    void drawFieldText(int, int, GuiText, int, bool) override {}
    void drawKeyField(int, int, GuiText, bool) override {}
    void drawScrollBar(int, int, int, const ScrollMetrics&, bool, bool) override {}
    void drawTabs(std::span<const std::string_view>, int) override {}

private:
    Record& r_;
};

class RecordingTheme final : public gui::Theme {
public:
    explicit RecordingTheme(Record& r) : r_(r) {}
    std::unique_ptr<gui::Painter> window(int x, int y, int width, int height, int depth,
                                         std::string_view title) override {
        r_.windows.emplace_back(title);
        return std::make_unique<RecordingPainter>(
            r_, gui::WindowStyle::forDepth(x, y, width, height, depth));
    }
    void menuBar(const gui::MenuBar&, gui::MenuId, int, int, gui::WindowButtons) override {
        ++r_.menuBars;
    }
    void bindingPrompt(std::span<const gui::OwnedText>, bool) override { ++r_.prompts; }
    void pointer(int, int, bool) override { ++r_.pointers; }
    void message(gui::GuiText text) override { r_.messages.emplace_back(text.view()); }

private:
    Record& r_;
};

} // namespace

TEST_CASE("GuiText: string literals are labels, other strings are data") {
    const GuiText literal = "LOAD";
    CHECK(literal.isLabel());
    CHECK(literal.view() == "LOAD");
    const std::string name = "Super Metroid.sfc";
    CHECK_FALSE(GuiText(name).isLabel());
    CHECK_FALSE(GuiText(std::string_view(name)).isLabel());
    CHECK(GuiText::label(name).isLabel());
}

TEST_CASE("the GUI draws windows, menus, pointer and message through its theme") {
    retroz::test::TempDir dir;
    std::ofstream(dir / "Super Metroid.sfc") << "x";
    GuiHarness h;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    Record r;
    h.g.setTheme(std::make_unique<RecordingTheme>(r));
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::About);
    h.g.openWindow(WindowId::Load);
    h.g.showMessage("HELLO");
    h.g.render();

    REQUIRE(r.windows.size() == 2);
    CHECK(r.find("RETROZ V" + std::string(retroz::kVersion)) != nullptr);
    CHECK(r.windows[1] == h.g.screen(WindowId::Load).title()); // the front window is last
    CHECK(r.menuBars == 1);
    CHECK(r.pointers == 1);
    CHECK(r.prompts == 0);
    CHECK(r.messages == std::vector<std::string>{"HELLO"});

    // The Load window's own words are labels; the file it lists (in green, and again under the
    // lists as the highlighted entry) is data.
    const auto* heading = r.find("FILENAME");
    REQUIRE(heading);
    CHECK(heading->label);
    std::vector<Ink> gameInks;
    for (const DrawnText& t : r.texts) {
        if (t.text != "Super Metroid.sfc") continue;
        CHECK_FALSE(t.label);
        gameInks.push_back(t.ink);
    }
    CHECK(gameInks == std::vector{Ink::Label, Ink::Value});
    const auto* load = r.find("LOAD");
    REQUIRE(load);
    CHECK(load->label);
    CHECK(std::ranges::count(r.buttons, static_cast<int>(gui::ButtonTone::LoadQuirk)) == 1);
}

TEST_CASE("a binding prompt replaces the pointer") {
    GuiHarness h;
    Record r;
    h.g.setTheme(std::make_unique<RecordingTheme>(r));
    h.g.open(nullptr, false);
    h.g.promptBinding({"PRESS A KEY"}, [](gui::Gui&, auto) {});
    h.g.render();
    CHECK(r.prompts == 1);
    CHECK(r.pointers == 0);
}

// --- High-resolution themes ---------------------------------------------------------------------

namespace {

// A plain high-resolution theme: grey windows with their text, nothing else.
class BoxTheme final : public gui::RasterTheme {
public:
    int frames = 0;

    void beginFrame(retroz::video::Frame& surface, float unit) override {
        RasterTheme::beginFrame(surface, unit);
        ++frames;
    }
    std::unique_ptr<gui::Painter> window(int x, int y, int width, int height, int depth,
                                         std::string_view title) override {
        raster().fillRect(snapped(static_cast<float>(x), static_cast<float>(y),
                                  static_cast<float>(width), static_cast<float>(height + 10)),
                          0xFF303030u);
        drawFitted(font_, static_cast<float>(x + 2), static_cast<float>(y + 8), title, 12,
                   zsnesWidth(title), 0xFFFFFFFFu);
        return std::make_unique<Body>(*this,
                                      gui::WindowStyle::forDepth(x, y, width, height, depth));
    }
    void menuBar(const gui::MenuBar&, gui::MenuId, int, int, gui::WindowButtons) override {
        raster().fillRect(snapped(0, 0, 256, 14), 0xFF202020u);
    }
    void bindingPrompt(std::span<const gui::OwnedText>, bool) override {}
    void pointer(int, int, bool) override {}
    void message(gui::GuiText) override {}

private:
    class Body final : public gui::Painter {
    public:
        Body(BoxTheme& theme, const gui::WindowStyle& s) : Painter(s), theme_(theme) {}

    protected:
        void drawText(int x, int y, GuiText s, Ink, const gui::TextOptions&) override {
            theme_.drawFitted(theme_.font_, static_cast<float>(style_.x + x - 1),
                              static_cast<float>(style_.y + y + 4), s.view(), 12,
                              BoxTheme::zsnesWidth(s.view()), 0xFFE0E0E0u);
        }
        void drawMarker(int, int, int, int) override {}
        void drawCursorBar(int, int, int, int) override {}
        void drawButton(int, int, int, int, GuiText, bool, gui::ButtonTone, int, int) override {}
        void drawCheckbox(int, int, bool, GuiText, int, bool) override {}
        void drawRadio(int, int, bool, GuiText, int, bool) override {}
        void drawSlider(int, int, int, int, GuiText) override {}
        void drawSunkenBox(int, int, int, int, bool, bool) override {}
        void drawFieldText(int, int, GuiText, int, bool) override {}
        void drawKeyField(int, int, GuiText, bool) override {}
        void drawScrollBar(int, int, int, const ScrollMetrics&, bool, bool) override {}
        void drawTabs(std::span<const std::string_view>, int) override {}

    private:
        BoxTheme& theme_;
    };

    gui::Font font_{gui::embeddedFont(gui::FontFace::PlexSansRegular)};
};

} // namespace

TEST_CASE("a high-resolution theme draws into the chrome only when something changed") {
    GuiHarness h;
    auto owned = std::make_unique<BoxTheme>();
    BoxTheme& theme = *owned;
    h.g.setTheme(std::move(owned));
    CHECK(h.g.highResolution());
    CHECK(h.g.systemCursor());
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::About);
    h.g.setChromeSize(512, 448);

    h.g.render();
    CHECK(theme.frames == 1);
    CHECK(h.g.takeChromeChanged());
    const auto& chrome = h.g.chrome();
    REQUIRE(chrome.width == 512);
    REQUIRE(chrome.height == 448);
    const auto [wx, wy] = h.g.windowPosition(WindowId::About);
    CHECK(chrome.at(static_cast<unsigned>(2 * wx + 4), static_cast<unsigned>(2 * wy + 40)) ==
          0xFF303030u);               // inside the window, at 2 pixels a unit
    CHECK(chrome.at(511, 447) == 0u); // nothing drawn is see-through

    // Nothing changed: no redraw. The system cursor means moving the mouse changes nothing.
    h.g.render();
    h.g.mouseMoved(100, 100);
    h.g.render();
    CHECK(theme.frames == 1);
    CHECK_FALSE(h.g.takeChromeChanged());

    // A change in what's drawn, and a new size, each redraw it.
    h.g.openWindow(WindowId::Reset);
    h.g.render();
    CHECK(theme.frames == 2);
    CHECK(h.g.takeChromeChanged());
    h.g.setChromeSize(768, 672);
    h.g.render();
    CHECK(theme.frames == 3);
    CHECK(h.g.chrome().width == 768);
}

TEST_CASE("the ZSNES theme leaves the chrome alone") {
    GuiHarness h;
    CHECK_FALSE(h.g.highResolution());
    h.g.open(nullptr, false);
    h.g.render();
    CHECK_FALSE(h.g.takeChromeChanged());
    CHECK(h.g.chrome().pixels.empty());
}

// --- Choosing a theme ---------------------------------------------------------------------------

TEST_CASE("GUI OPTIONS: THEME offers the themes, with the unbuilt one greyed out") {
    using retroz::config::GuiTheme;
    CHECK(gui::themeAvailable(GuiTheme::Zsnes));
    CHECK(gui::themeAvailable(GuiTheme::Blackbird));
    CHECK_FALSE(gui::themeAvailable(GuiTheme::Win32));
    CHECK(gui::effectiveTheme(GuiTheme::Win32) == GuiTheme::Zsnes);

    GuiHarness h;
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::GuiOptions);

    // Clicking WIN32's radio button, which this build doesn't have yet: a message, and nothing
    // changes.
    const auto [wx, wy] = h.g.windowPosition(WindowId::GuiOptions);
    h.g.mouseMoved(wx + 180, wy + 164);
    h.g.mouseButton(true);
    h.g.mouseButton(false);
    CHECK(h.g.message() == "WIN32 ISN'T AVAILABLE YET.");
    CHECK(h.settings.gui.theme == GuiTheme::Zsnes);
    CHECK_FALSE(h.g.highResolution());

    // The row draws ZSNES chosen and WIN32 disabled.
    gui::DisplayList list;
    h.g.setTheme(std::make_unique<gui::RecordingTheme>(list));
    h.g.render();
    std::vector<std::pair<std::string, bool>> themes; // label, enabled
    for (const auto& op : list.ops) {
        const auto* c = std::get_if<gui::ops::Check>(&op);
        if (c && c->radio && c->y == 160) {
            themes.emplace_back(c->label, c->enabled);
            CHECK(c->on == (c->label == "ZSNES"));
        }
    }
    CHECK(themes == std::vector<std::pair<std::string, bool>>{
                        {"ZSNES", true}, {"BLACKBIRD", true}, {"WIN32", false}});

    // L picks BLACKBIRD, which switches at once; Z goes back.
    h.g.themeChanged();
    h.g.key(gui::GuiKey::Character, 'l');
    CHECK(h.settings.gui.theme == GuiTheme::Blackbird);
    CHECK(h.g.highResolution());
    CHECK(h.g.systemCursor());
    h.g.key(gui::GuiKey::Character, 'z');
    CHECK(h.settings.gui.theme == GuiTheme::Zsnes);
    CHECK_FALSE(h.g.highResolution());
}

TEST_CASE("a theme this build lacks falls back to ZSNES's, keeping the setting") {
    GuiHarness h;
    h.settings.gui.theme = retroz::config::GuiTheme::Win32; // e.g. from a newer build's cfg
    h.g.themeChanged();
    CHECK_FALSE(h.g.highResolution());
    CHECK(h.settings.gui.theme == retroz::config::GuiTheme::Win32);
    h.g.open(nullptr, false);
    h.g.render();
    CHECK(h.g.frame().width == gui::kGuiWidth);
}
