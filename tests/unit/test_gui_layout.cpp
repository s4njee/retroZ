// The layout lint: every window, drawn through the recording theme, keeps its widgets and text
// inside itself, and passes program labels and user data as such. Themes draw each widget in
// the rectangle ZSNES gives it, so this holds for every theme.
#include "GuiTestHost.h"
#include "TestUtil.h"
#include "gui/DisplayList.h"
#include "gui/Utf8.h"
#include "gui/screens/Screens.h"
#include "platform/Platform.h"

#include <doctest.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <string>
#include <vector>

namespace gui = retroz::gui;
namespace ops = gui::ops;
using gui::WindowId;
using retroz::test::GuiHarness;

namespace {

struct Box {
    int x1, y1, x2, y2; // inclusive, window-relative
};

int chars(const std::string& s, const gui::TextOptions& o = {}) {
    const auto n = static_cast<int>(gui::utf8Length(s));
    return o.maxChars >= 0 ? std::min(n, o.maxChars) : n;
}

// Where ZSNES text at (x, y) goes: 5x5 glyphs from (x-1, y-1), 6 units a character, and the
// shadow one unit right and down (or left and down).
Box textBox(int x, int y, int n, bool shadowLeft = false) {
    return {shadowLeft ? x - 2 : x - 1, y - 1, x + 6 * n - 2, y + 4};
}

struct Visitor {
    std::vector<std::pair<std::string, Box>>& out;
    std::vector<std::string>& labels;

    void label(const std::string& s, bool isLabel) {
        if (isLabel) labels.push_back(s);
    }
    void operator()(const ops::Window&) {}
    void operator()(const ops::Text& t) {
        label(t.text, t.label);
        if (t.text.empty()) return;
        out.emplace_back("text \"" + t.text + "\"",
                         textBox(t.x, t.y, chars(t.text, t.options), t.options.shadowLeft));
    }
    void operator()(const ops::Marker& m) {
        out.emplace_back("marker", Box{m.x1, m.y1, m.x2, m.y2});
    }
    void operator()(const ops::CursorBar& c) {
        out.emplace_back("cursor bar", Box{c.x1, c.y, c.x2 + 1, c.y + c.rows - 1});
    }
    void operator()(const ops::Button& b) {
        label(b.label, b.isLabel);
        out.emplace_back("button \"" + b.label + "\"", Box{b.x1, b.y1, b.x2 + 1, b.y2});
    }
    void operator()(const ops::Check& c) {
        label(c.label, c.isLabel);
        const int ty = c.radio ? c.y + 3 : c.y + 5;
        const Box text = textBox(c.x + 15, ty, chars(c.label));
        out.emplace_back("check \"" + c.label + "\"",
                         Box{c.x, c.y, std::max(c.x + 9, text.x2), std::max(c.y + 9, text.y2)});
    }
    void operator()(const ops::Slider& s) {
        const Box value = textBox(s.minX + s.width + 6, s.y - 1, chars(s.value));
        out.emplace_back("slider", Box{s.minX - 4, s.y - 4, value.x2, s.y + 5});
    }
    void operator()(const ops::SunkenBox& b) {
        out.emplace_back("sunken box",
                         Box{b.x1 - 1, b.y1 - 1, b.x2 + (b.rightBorder ? 2 : 1), b.y2 + 1});
    }
    void operator()(const ops::FieldText& f) {
        int n = chars(f.value);
        if (f.visibleChars >= 0) n = std::min(n, f.visibleChars);
        out.emplace_back("field \"" + f.value + "\"", textBox(f.x, f.y, n + (f.cursor ? 1 : 0)));
    }
    void operator()(const ops::KeyField& k) {
        out.emplace_back("key field", Box{k.x, k.y, k.x + 22, k.y + 8});
    }
    void operator()(const ops::ScrollBar& s) {
        out.emplace_back("scroll bar", Box{s.x, s.y, s.x + 9, s.y + s.barSize - 1});
    }
    void operator()(const ops::Tabs& t) {
        int right = 0;
        for (const auto& l : t.labels) {
            label(l, true);
            right += 10 + 6 * static_cast<int>(l.size());
        }
        out.emplace_back("tabs", Box{0, 10, right - 2, 22});
    }
    void operator()(const ops::Menu&) {}
    void operator()(const ops::Prompt&) {}
    void operator()(const ops::Pointer&) {}
    void operator()(const ops::Message&) {}
};

// Checks the front window of a recorded frame.
void lint(const gui::DisplayList& list, std::string_view name) {
    const ops::Window* window = nullptr;
    std::vector<std::pair<std::string, Box>> boxes;
    std::vector<std::string> labels;
    Visitor v{boxes, labels};
    for (const auto& op : list.ops) {
        if (const auto* w = std::get_if<ops::Window>(&op)) {
            window = w; // the last one is the front window
            boxes.clear();
            labels.clear();
            continue;
        }
        std::visit(v, op);
    }
    REQUIRE_MESSAGE(window, name);
    labels.push_back(window->title);
    for (const auto& [what, b] : boxes) {
        INFO(name, ": ", what, " at ", b.x1, ",", b.y1, "..", b.x2, ",", b.y2, " in a ",
             window->width, "x", window->height + 10, " window");
        CHECK(b.x1 >= 0);
        CHECK(b.y1 >= 0);
        CHECK(b.x2 <= window->width);
        CHECK(b.y2 <= window->height + 9);
    }
    // Program labels are plain ASCII: anything else came from a file, a core or the user.
    for (const auto& l : labels) {
        INFO(name, ": label \"", l, "\"");
        CHECK(std::ranges::all_of(l, [](char c) { return c >= 0x20 && c < 0x7F; }));
    }
}

} // namespace

TEST_CASE("layout lint: every window keeps its contents inside itself") {
    for (std::size_t i = 1; i < gui::kWindowCount; ++i) {
        const auto id = static_cast<WindowId>(i);
        if (!gui::createScreen(id)) continue; // a ZSNES window retroZ doesn't have
        GuiHarness h;
        h.host.core = "Snes9x";
        gui::DisplayList list;
        h.g.setTheme(std::make_unique<gui::RecordingTheme>(list));
        h.g.open(nullptr, false);
        h.g.openWindow(id);
        list.ops.clear();
        h.g.render();
        lint(list, std::format("window {}", i));
    }
}

TEST_CASE("layout lint: GUI OPTIONS with Blackbird's options in place of the sliders") {
    GuiHarness h;
    h.settings.gui.theme = retroz::config::GuiTheme::Blackbird;
    gui::DisplayList list;
    h.g.setTheme(std::make_unique<gui::RecordingTheme>(list));
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::GuiOptions);
    list.ops.clear();
    h.g.render();
    lint(list, "GUI OPTIONS (Blackbird)");
}

TEST_CASE("layout lint: long and non-ASCII names stay inside the Load window") {
    retroz::test::TempDir dir;
    for (const char* name :
         {"A very long game name that goes on and on and on (Europe) (En,Fr,De,Es,It).sfc",
          "\xEF\xBD\xB1\xEF\xBD\xB2\xEF\xBD\xB3 caf\xC3\xA9 \xF0\x9F\x8E\xAE.smc", "Zelda.sfc"}) {
        std::ofstream(dir / retroz::platform::pathFromUtf8(name)) << "x";
    }
    std::filesystem::create_directory(dir / "A folder with a long name, much longer than eleven");
    GuiHarness h;
    h.settings.load.dir = retroz::platform::pathToUtf8(dir.path());
    gui::DisplayList list;
    h.g.setTheme(std::make_unique<gui::RecordingTheme>(list));
    h.g.open(nullptr, false);
    h.g.openWindow(WindowId::Load);
    list.ops.clear();
    h.g.render();
    lint(list, "Load");

    // The names reach the theme whole, as UTF-8.
    const bool found = std::ranges::any_of(list.ops, [](const gui::Op& op) {
        const auto* t = std::get_if<ops::Text>(&op);
        return t && t->text.starts_with("\xEF\xBD\xB1") && !t->label;
    });
    CHECK(found);
}

TEST_CASE("layout lint: the drop-down menus fit the screen") {
    GuiHarness h;
    h.g.menuBar().setRecent({std::string(60, 'X'), "\xEF\xBD\xB1\xEF\xBD\xB2"}, false);
    for (auto id : {gui::MenuId::Recent, gui::MenuId::Game, gui::MenuId::Config, gui::MenuId::Cheat,
                    gui::MenuId::NetPlay, gui::MenuId::Misc}) {
        const auto& m = h.g.menuBar().menu(id);
        INFO("menu ", static_cast<int>(id));
        CHECK(m.right() <= gui::kGuiWidth - 1);
        CHECK(m.bottom() <= gui::kGuiHeight);
        // Items are padded with spaces; what shows must end inside the drop-down's right edge
        // (DisplayMenu: x + 4 + 6 * chars).
        for (int row = 0; row < static_cast<int>(m.items.size()); ++row) {
            if (m.items[static_cast<std::size_t>(row)].state == gui::ItemState::Separator) continue;
            const std::string item = gui::trimmedItem(m, row);
            CHECK(m.textX + 6 * static_cast<int>(item.size()) - 1 <= m.x + 4 + 6 * m.chars);
        }
    }
    const auto& recent = h.g.menuBar().menu(gui::MenuId::Recent).items;
    CHECK(recent[0].data == std::string(60, 'X'));
    CHECK(recent[1].data == "\xEF\xBD\xB1\xEF\xBD\xB2");
    CHECK(recent[1].verbatim);
    CHECK_FALSE(recent[2].verbatim);
}
