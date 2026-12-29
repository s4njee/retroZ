#include "GuiTestHost.h"
#include "gui/Gui.h"

#include <doctest.h>

#include <algorithm>

namespace gui = retroz::gui;
using gui::GuiKey;
using gui::MenuId;
using gui::WindowId;

namespace {

using retroz::test::GuiHarness;

retroz::video::Frame grey() {
    retroz::video::Frame f;
    f.width = 256;
    f.height = 224;
    f.pixels.assign(256 * 224, 0xFF808080u);
    return f;
}

void click(gui::Gui& g, int x, int y) {
    g.mouseMoved(x, y);
    g.mouseButton(true);
    g.mouseButton(false);
}

} // namespace

TEST_CASE("the GUI opens with the GAME menu, as ZSNES's esctomenu default does") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    CHECK(g.openMenu() == MenuId::Game);
    CHECK(g.menuRow() == 0);
}

TEST_CASE("Esc resumes only when a game is loaded") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Escape);
    CHECK(host.resumes == 0);

    const auto frame = grey();
    g.open(&frame, true);
    g.key(GuiKey::Escape);
    CHECK(host.resumes == 1);
}

TEST_CASE("arrow keys walk the menu, skipping separators and wrapping") {
    GuiHarness h;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);

    g.key(GuiKey::Down);
    CHECK(g.menuRow() == 1); // RUN
    g.key(GuiKey::Down);
    g.key(GuiKey::Down);
    CHECK(g.menuRow() == 4); // past the separator to SAVE STATE
    g.key(GuiKey::Up);
    CHECK(g.menuRow() == 2);
    g.key(GuiKey::Up);
    g.key(GuiKey::Up);
    g.key(GuiKey::Up);
    CHECK(g.menuRow() == 9); // from the top row Up wraps to QUIT (DISC is row 7)
    g.key(GuiKey::Down);
    CHECK(g.menuRow() == 0); // and Down from QUIT back to the top

    g.key(GuiKey::Right);
    CHECK(g.openMenu() == MenuId::Config);
    CHECK(g.menuRow() == 0);
    g.key(GuiKey::Left);
    g.key(GuiKey::Left);
    g.key(GuiKey::Left);
    CHECK(g.openMenu() == MenuId::Misc); // Recent wraps to MISC
    g.key(GuiKey::Right);
    CHECK(g.openMenu() == MenuId::Recent);
}

TEST_CASE("hotkeys switch menus and select items") {
    GuiHarness h;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.key(GuiKey::Character, 'q');
    CHECK(g.menuRow() == 9);
    g.key(GuiKey::Character, 'C');
    CHECK(g.openMenu() == MenuId::Config);
    g.key(GuiKey::Character, 'v');
    CHECK(g.menuRow() == 6); // VIDEO
    g.key(GuiKey::Character, 'x');
    CHECK(g.openMenu() == MenuId::None);
}

TEST_CASE("RUN resumes and QUIT quits") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.key(GuiKey::Down);
    g.key(GuiKey::Enter);
    CHECK(host.resumes == 1);
    g.key(GuiKey::Character, 'q');
    g.key(GuiKey::Enter);
    CHECK(host.quits == 1);
}

TEST_CASE("without a game, RUN and RESET do nothing but QUIT still works") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Down);
    g.key(GuiKey::Enter);
    g.key(GuiKey::Down);
    g.key(GuiKey::Enter);
    CHECK(host.resumes == 0);
    CHECK(g.windows().empty());
    g.key(GuiKey::Character, 'q');
    g.key(GuiKey::Enter);
    CHECK(host.quits == 1);
}

TEST_CASE("RESET asks first; the keyboard answers it") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.key(GuiKey::Character, 'e');
    g.key(GuiKey::Enter);
    REQUIRE(g.windows() == std::vector{WindowId::Reset});
    CHECK(g.openMenu() == MenuId::None);

    g.key(GuiKey::Enter); // NO is preselected
    CHECK(host.resets == 0);
    CHECK(g.windows().empty());
    CHECK(g.openMenu() == MenuId::Game); // the keyboard path reopens the menu

    g.key(GuiKey::Enter); // RESET is still selected
    g.key(GuiKey::Left);  // YES
    g.key(GuiKey::Enter);
    CHECK(host.resets == 1);
    CHECK(g.windows().empty());

    g.openWindow(WindowId::Reset);
    g.key(GuiKey::Character, 'y');
    CHECK(host.resets == 2);
}

TEST_CASE("Esc closes the front window before resuming") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.openWindow(WindowId::Reset);
    g.key(GuiKey::Escape);
    CHECK(g.windows().empty());
    CHECK(host.resumes == 0);
    CHECK(g.openMenu() == MenuId::Game);
}

TEST_CASE("clicking the menu bar opens menus; clicking elsewhere closes them") {
    GuiHarness h;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    click(g, 60, 8); // CONFIG
    CHECK(g.openMenu() == MenuId::Config);
    click(g, 200, 200);
    CHECK(g.openMenu() == MenuId::None);
    click(g, 8, 8); // the recent-games arrow
    CHECK(g.openMenu() == MenuId::Recent);
}

TEST_CASE("hovering a drop-down selects rows; clicking an item runs it") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.mouseMoved(30, 18 + 1 * 10 + 5); // over RUN
    CHECK(g.menuRow() == 1);
    g.mouseMoved(30, 18 + 3 * 10 + 5); // over the separator: the row stays
    CHECK(g.menuRow() == 1);
    g.mouseMoved(30, 18 + 1 * 10 + 5);
    g.mouseButton(true);
    g.mouseButton(false);
    CHECK(host.resumes == 1);
}

TEST_CASE("the reset buttons trigger on release, and only inside the button") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.openWindow(WindowId::Reset);
    const auto geo = gui::defaultWindowGeometry(WindowId::Reset);

    // Press YES, drag off it, release: nothing.
    g.mouseMoved(geo.x + 30, geo.y + 35);
    g.mouseButton(true);
    g.mouseMoved(geo.x + 70, geo.y + 35);
    g.mouseButton(false);
    CHECK(host.resets == 0);
    CHECK(g.windows().size() == 1);

    // Press and release on YES.
    click(g, geo.x + 30, geo.y + 35);
    CHECK(host.resets == 1);
    CHECK(g.windows().empty());
    CHECK(g.openMenu() == MenuId::None); // the mouse path doesn't reopen the menu

    g.openWindow(WindowId::Reset);
    click(g, geo.x + 90, geo.y + 35); // NO
    CHECK(host.resets == 1);
    CHECK(g.windows().empty());
}

TEST_CASE("windows can be dragged by the title bar and closed with the x icon") {
    GuiHarness h;
    auto& g = h.g;
    const auto frame = grey();
    g.open(&frame, true);
    g.openWindow(WindowId::Reset);
    const auto geo = gui::defaultWindowGeometry(WindowId::Reset);

    g.mouseMoved(geo.x + 20, geo.y + 4);
    g.mouseButton(true);
    g.mouseMoved(geo.x + 50, geo.y + 64);
    g.mouseButton(false);
    // Now 30 right and 60 down: the close icon moved with it.
    click(g, geo.x + 30 + geo.width - 5, geo.y + 60 + 5);
    CHECK(g.windows().empty());
}

TEST_CASE("dragging can't lift a window into the menu bar") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.openWindow(WindowId::Reset);
    const auto geo = gui::defaultWindowGeometry(WindowId::Reset);
    g.mouseMoved(geo.x + 20, geo.y + 4);
    g.mouseButton(true);
    g.mouseMoved(geo.x + 20, 0);
    CHECK(g.mouseY() == 16);
    g.mouseButton(false);
    // The title bar now starts 4 pixels above the pointer's clamp: y = 16 - 4.
    click(g, geo.x + geo.width - 5, 12 + 5);
    CHECK(g.windows().empty());
}

TEST_CASE("clicking a back window brings it to the front") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.openWindow(WindowId::About); // 33,20 190x190
    g.openWindow(WindowId::Reset); // 56,60 144x42, in front
    CHECK(g.windows().back() == WindowId::Reset);
    click(g, 40, 180); // inside About, outside Reset
    CHECK(g.windows().back() == WindowId::About);
}

TEST_CASE("menu-bar window buttons fire on release inside them") {
    GuiHarness h;
    auto& host = h.host;
    auto& g = h.g;
    g.open(nullptr, false);
    click(g, 248, 8);
    CHECK(host.quits == 1);
    click(g, 237, 8);
    CHECK(host.fullscreens == 1);
    g.mouseMoved(248, 8);
    g.mouseButton(true);
    g.mouseMoved(100, 100);
    g.mouseButton(false);
    CHECK(host.quits == 1);
}

TEST_CASE("Windows layout splits the left button into fullscreen and minimize") {
    GuiHarness h(gui::WindowButtons::Windows);
    auto& host = h.host;
    auto& g = h.g;
    g.open(nullptr, false);
    click(g, 237, 5);
    CHECK(host.fullscreens == 1);
    click(g, 237, 11);
    CHECK(host.minimizes == 1);
}

TEST_CASE("unimplemented items show a message instead of doing nothing") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Character, 'c');
    g.key(GuiKey::Character, 'd');
    g.key(GuiKey::Down);
    g.key(GuiKey::Enter); // CHIP CFG, below DEVICES
    CHECK(g.openMenu() == MenuId::Config);
    CHECK(g.windows().empty());
    CHECK(g.message() == "CHIP CFG ISN'T AVAILABLE YET.");
    g.render();
    // The message is drawn at row 210; something other than the backdrop is there now.
    bool drawn = false;
    for (int x = 20; x < 200; ++x) drawn |= g.canvas().at(x, 210) != 1;
    CHECK(drawn);
}

TEST_CASE("render produces a 256x224 frame") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.render();
    CHECK(g.frame().width == 256);
    CHECK(g.frame().height == 224);
    CHECK(g.frame().pixels.size() == 256u * 224u);
}

TEST_CASE("CONFIG CORES opens after BIOS") {
    GuiHarness h;
    auto& g = h.g;
    g.open(nullptr, false);
    g.key(GuiKey::Character, 'c');
    REQUIRE(g.openMenu() == MenuId::Config);
    for (int i = 0; i < 11; ++i) g.key(GuiKey::Down);
    g.key(GuiKey::Enter);
    CHECK(g.isOpen(WindowId::Cores));
}
