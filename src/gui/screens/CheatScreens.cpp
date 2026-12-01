// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/CheatScreens.h"

#include "emu/CheatCodes.h"
#include "gui/Gui.h"
#include "gui/screens/Screens.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace retroz::gui {

using widgets::hitsCheckbox;
using widgets::hitsRadio;
using widgets::inArea;

namespace {

constexpr int kListRows = 12;           // visible list rows
constexpr int kRowHeight = 7;           // pixels per row
constexpr std::size_t kCodeColumn = 12; // characters of the CODE column
constexpr std::size_t kMaxCode = 64;    // characters ADD CODE takes (ZSNES: 14)

std::string upperCase(std::string s) {
    std::ranges::transform(s, s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// A cheat's code as the list shows it; a RAM cheat's as address=value.
std::string codeText(const emu::Cheat& c, int addressDigits) {
    return c.ram ? std::format("{:0{}X}={:0{}X}", c.address, addressDigits, c.value, c.bytes * 2)
                 : upperCase(c.code);
}

// DisplayGUICheatConv: "CODE         TGL DESCRIPTION". retroZ: codes too long for the column
// end in "..".
std::string cheatRow(const emu::Cheat& c, int addressDigits) {
    std::string code = codeText(c, addressDigits);
    if (code.size() > kCodeColumn) code = code.substr(0, kCodeColumn - 2) + "..";
    code.resize(kCodeColumn, ' ');
    return std::format("{} {} {}", code, c.enabled ? "ON " : "OFF", c.description.substr(0, 18));
}

// The text cursor of a box, shown while bit 3 of the flash counter is clear (GUICCFlash).
bool cursorOn(Gui& gui) { return (gui.flash() & 8u) == 0; }

} // namespace

// --- CHEAT ----------------------------------------------------------------------------------

void CheatScreen::opened(Gui& gui) {
    focus_ = gui.cheatFocus();
    const auto* list = gui.host().cheats();
    const int count = list ? static_cast<int>(list->size()) : 0;
    cursor_ = std::clamp(cursor_, 0, std::max(count - 1, 0));
    view_ = std::clamp(view_, 0, std::max(count - kListRows, 0));
}

void CheatScreen::draw(Gui& gui, WindowPainter& p) {
    const auto* list = gui.host().cheats();
    const int count = list ? static_cast<int>(list->size()) : 0;
    const auto memory = gui.host().cheatMemory();
    const int digits = memory.empty() ? 6 : memory.addressDigits();

    p.text(6, 13, "CODE          TGL DESCRIPTION");
    p.text(6, 132, "ENTER CODE:");
    p.text(6, 143, "DESCRIPTION:");
    // retroZ: the formats of the running system (ZSNES: GAME GENIE, PAR, AND GF), and the full
    // code of a selected cheat too long for its column.
    const auto system = gui.gameInfo().systemId;
    p.text(11, 154, std::format("VALID CODES: {}", emu::codeFormats(system)));
    const std::string selected = focus_ == 0 && list && cursor_ < count
                                     ? codeText((*list)[static_cast<std::size_t>(cursor_)], digits)
                                     : std::string{};
    if (selected.size() > kCodeColumn) {
        p.text(11, 164, "SELECTED CODE:");
        p.textGreen(11, 172, toGuiText(selected.substr(0, 36)));
        if (selected.size() > 36) {
            const std::string rest = selected.substr(36);
            p.textGreen(11, 180, toGuiText(rest.size() > 36 ? rest.substr(0, 34) + ".." : rest));
        }
    } else {
        p.text(11, 164, "NOTE: YOU MAY HAVE TO RESET THE GAME");
        if (!system || system == systems::SystemId::SNES || system == systems::SystemId::GB ||
            system == systems::SystemId::GBC) {
            p.text(11, 172, "AFTER ENTERING THE CODE. REMEMBER TO");
            p.text(11, 180, "INSERT THE \"-\" FOR GAME GENIE CODES.");
        } else {
            p.text(11, 172, "AFTER ENTERING THE CODE. JOIN THE");
            p.text(11, 180,
                   system == systems::SystemId::NES ? "PARTS OF A CODE WITH \"+\"."
                                                    : "LINES OF A CODE WITH \"+\".");
        }
    }

    const std::uint8_t base = p.front() ? 217 : 211;
    const int held = gui.pressedButton();
    p.button(5, 113, 47, 124, "REMOVE", held == 5, base);
    p.button(52, 113, 94, 124, "TOGGLE", held == 6, base);
    p.button(99, 113, 141, 124, "SAVE", held == 7, base);
    p.button(146, 113, 188, 124, "LOAD", held == 8, base);
    p.button(193, 113, 235, 124, "FIX", held == 33, base);
    p.button(212, 134, 236, 145, "ADD", held == 9, base);

    p.sunkenBox(5, 20, 229, 108, 167, false);
    if (focus_ == 0 && count > 0) {
        p.listHighlight(5, 229, (cursor_ - view_) * kRowHeight + 22, 7, 224);
    }
    for (int i = 0; list && i < kListRows && view_ + i < count; ++i) {
        const auto index = static_cast<std::size_t>(view_) + static_cast<std::size_t>(i);
        const std::string row = toGuiText(cheatRow((*list)[index], digits));
        p.textColor(12, 24 + kRowHeight * i, row, 223);
        p.textColor(11, 23 + kRowHeight * i, row, p.front() ? 221 : 222);
    }
    p.scrollBar(231, 20, view_, count, kListRows, 89);

    // The input boxes; the one with the keyboard is drawn red.
    const std::uint8_t active = p.front() ? 226 : 227;
    p.sunkenBox(82, 129, 172, 136, focus_ == 1 ? active : 167);
    p.sunkenBox(82, 140, 196, 147, focus_ == 2 ? active : 167);
    p.fieldText(84, 132, toGuiText(code_), 14, focus_ == 1 && cursorOn(gui));
    p.fieldText(84, 143, toGuiText(desc_), -1, focus_ == 2 && cursorOn(gui));

    p.checkbox(11, 186, gui.settings().cheats.autoLoad, "AUTO-LOAD .CHT FILE AT GAME LOAD",
               focus_ == 0 ? 0 : -1);
}

void CheatScreen::moveCursor(Gui& gui, int to) {
    const auto* list = gui.host().cheats();
    const int count = list ? static_cast<int>(list->size()) : 0;
    if (count == 0) return;
    cursor_ = std::clamp(to, 0, count - 1);
    if (cursor_ < view_) view_ = cursor_;
    if (cursor_ >= view_ + kListRows) view_ = cursor_ - kListRows + 1;
}

void CheatScreen::click(Gui& gui, int x, int y) {
    // DisplayGUICheatClick: GUIBoxVar picks the part with the keyboard.
    if (inArea(x, y, 5, 20, 181, 110)) focus_ = 0;
    if (inArea(x, y, 82, 129, 173, 136)) focus_ = 1;
    if (inArea(x, y, 82, 140, 196, 147)) focus_ = 2;
    auto* list = gui.host().cheats();
    const int count = list ? static_cast<int>(list->size()) : 0;
    if (inArea(x, y, 231, 20, 238, 27) && view_ > 0) --view_; // the scroll arrows
    if (inArea(x, y, 231, 101, 238, 108) && view_ + kListRows < count) ++view_;
    if (focus_ == 0 && inArea(x, y, 5, 23, 229, 21 + kListRows * kRowHeight)) {
        const int index = (y - 22) / kRowHeight + view_;
        if (index < count) cursor_ = index;
    }
    const std::array<std::array<int, 5>, 6> buttons{{{5, 113, 47, 124, 5},
                                                     {52, 113, 94, 124, 6},
                                                     {99, 113, 141, 124, 7},
                                                     {146, 113, 188, 124, 8},
                                                     {212, 134, 236, 145, 9},
                                                     {193, 113, 235, 124, 33}}};
    for (const auto& b : buttons) {
        if (inArea(x, y, b[0], b[1], b[2], b[3])) gui.holdButton(b[0], b[1], b[2], b[3], b[4]);
    }
    if (hitsCheckbox(x, y, 11, 186)) {
        gui.settings().cheats.autoLoad = !gui.settings().cheats.autoLoad;
        gui.host().settingsChanged();
    }
}

void CheatScreen::buttonReleased(Gui& gui, int button) {
    switch (button) {
    case 5: remove(gui); break;
    case 6: toggle(gui); break;
    case 7: gui.host().saveCheatFile(); break;
    case 8:
        if (gui.host().loadCheatFile()) cursor_ = view_ = 0;
        break;
    case 33: gui.showMessage("FIX ISN'T AVAILABLE IN RETROZ."); break;
    case 9: add(gui); break;
    default: break;
    }
}

void CheatScreen::add(Gui& gui) {
    // ProcessCheatCode: needs a code and room in the list.
    auto* list = gui.host().cheats();
    if (!list || code_.empty() || list->size() >= emu::kMaxCheats) return;
    // retroZ: the core wouldn't say if it can't read the code, so check it here.
    const auto checked = emu::checkCode(gui.gameInfo().systemId, code_);
    if (!checked) {
        gui.showMessage("INVALID CODE.");
        focus_ = 1;
        return;
    }
    emu::Cheat cheat;
    cheat.code = checked->code;
    cheat.description = desc_.empty() ? checked->type : desc_;
    list->push_back(std::move(cheat));
    code_.clear();
    desc_.clear();
    focus_ = 1;
    moveCursor(gui, static_cast<int>(list->size()) - 1);
    gui.host().cheatsChanged();
}

void CheatScreen::remove(Gui& gui) {
    auto* list = gui.host().cheats();
    if (!list || list->empty()) return;
    list->erase(list->begin() + cursor_);
    moveCursor(gui, cursor_);
    view_ = std::clamp(view_, 0, std::max(static_cast<int>(list->size()) - kListRows, 0));
    gui.host().cheatsChanged();
}

void CheatScreen::toggle(Gui& gui) const {
    auto* list = gui.host().cheats();
    if (!list || list->empty()) return;
    auto& cheat = (*list)[static_cast<std::size_t>(cursor_)];
    cheat.enabled = !cheat.enabled;
    gui.host().cheatsChanged();
}

void CheatScreen::key(Gui& gui, GuiKey key, char character, char upper) {
    // GUICheatKeys.
    gui.resetFlash();
    if (focus_ == 1 || focus_ == 2) {
        std::string& field = focus_ == 1 ? code_ : desc_;
        const std::size_t limit = focus_ == 1 ? kMaxCode : 18;
        if (key == GuiKey::Backspace) {
            if (!field.empty()) field.pop_back();
        } else if (key == GuiKey::Tab || key == GuiKey::Enter) {
            if (focus_ == 1) {
                if (!code_.empty()) focus_ = 2; // on to the description
            } else if (key == GuiKey::Enter) {
                add(gui);
            } else {
                focus_ = 1;
            }
        } else if (key == GuiKey::Character && field.size() < limit) {
            field += character;
        }
        return;
    }
    switch (upper) {
    case 'R': remove(gui); return;
    case 'T': toggle(gui); return;
    case 'S': gui.host().saveCheatFile(); return;
    case 'L': buttonReleased(gui, 8); return;
    case 'F': buttonReleased(gui, 33); return;
    case 'A':
        gui.settings().cheats.autoLoad = !gui.settings().cheats.autoLoad;
        gui.host().settingsChanged();
        return;
    default: break;
    }
    switch (key) {
    case GuiKey::Home: moveCursor(gui, 0); break;
    case GuiKey::End: moveCursor(gui, 1 << 20); break;
    case GuiKey::Up: moveCursor(gui, cursor_ - 1); break;
    case GuiKey::Down: moveCursor(gui, cursor_ + 1); break;
    case GuiKey::PageUp: moveCursor(gui, cursor_ - kListRows); break;
    case GuiKey::PageDown: moveCursor(gui, cursor_ + kListRows); break;
    case GuiKey::Tab: focus_ = 1; break;
    default: break;
    }
}

// --- CHEAT SEARCH -----------------------------------------------------------------------------

int CheatSearchScreen::width() const {
    static constexpr std::array<int, 4> kWidths{170, 180, 185, 170};
    return kWidths[static_cast<std::size_t>(mode_)];
}

int CheatSearchScreen::height() const { return mode_ == 3 ? 165 : 150; }

std::uint32_t CheatSearchScreen::maxValue() const {
    static constexpr std::array<std::uint32_t, 4> kMasks{0xFFu, 0xFFFFu, 0xFFFFFFu, 0xFFFFFFFFu};
    return kMasks[static_cast<std::size_t>(size_)]; // SrcMask
}

std::string CheatSearchScreen::format(std::uint32_t value) const {
    // converthex prints two digits per byte; convertnum prints decimal.
    return base_ == 1 ? std::format("{:0{}X}", value, (size_ + 1) * 2) : std::to_string(value);
}

bool CheatSearchScreen::overValue() const {
    if (input_.empty()) return false;
    const std::uint64_t v = std::stoull(input_, nullptr, base_ == 1 ? 16 : 10);
    return v > maxValue();
}

void CheatSearchScreen::guiReopened(Gui&) {
    if (mode_ == 2) mode_ = 1; // StartGUI goes back from the results to the search
}

void CheatSearchScreen::draw(Gui& gui, WindowPainter& p) {
    auto* search = gui.host().cheatSearch();
    const std::uint8_t base = p.front() ? 217 : 211;
    const int held = gui.pressedButton();
    const std::uint8_t green = p.front() ? 221 : 222;
    const auto valueField = [&](int x, int y, bool cursor) {
        // GUIOuttextwin2 twice: the shadow, then the value; red when it's too big.
        const std::string text = input_ + (cursor ? "_" : "");
        const bool over = overValue();
        p.textColor(x + 1, y + 1, text, over ? 202 : 223);
        p.textColor(x, y, text, over ? 207 : green);
    };

    if (mode_ == 0) {
        p.textYellow(6, 16, "SELECT SIZE AND FORMAT:");
        p.radio(11, 28, size_ == 0, "1 BYTE  [0..255]", 0);
        p.radio(11, 38, size_ == 1, "2 BYTES [0..65535]", 0);
        p.radio(11, 48, size_ == 2, "3 BYTES [0..16777215]", 0);
        p.radio(11, 58, size_ == 3, "4 BYTES [0..4294967295]", 0);
        p.radio(11, 73, base_ == 0, "DEC (BASE 10)", 0);
        p.radio(11, 83, base_ == 1, "HEX (BASE 16)", 0);
        p.textYellow(6, 101, "SELECT SEARCH TYPE:");
        p.radio(11, 113, type_ == 0, "EXACT VALUE SEARCH", 0);
        p.radio(11, 123, type_ == 1, "COMPARATIVE SEARCH", 0);
        p.button(95, 140, 140, 152, "START", held == 50, base, 0, 1);
        return;
    }

    if (mode_ == 1) {
        const bool waiting = search && search->waiting();
        if (waiting) {
            p.text(5, 20, "NOW RETURN TO YOUR GAME");
            p.text(5, 30, "AND COME BACK WHEN ");
            p.text(5, 40, "THE NEXT SEARCH");
            p.text(5, 50, "SHOULD BE PROCESSED");
        } else if (type_ == 0) {
            p.text(5, 20, "ENTER VALUE:");
            p.text(5, 65, "MAX VALUE:");
            p.sunkenBox(10, 40, 80, 47);
            valueField(12, 41, cursorOn(gui));
            p.text(71, 65, format(maxValue()));
        } else {
            p.textYellow(6, 16, "SELECT COMPARISON:");
            p.radio(11, 33, compare_ == 0, "NEW VALUE IS > OLD VALUE", 0);
            p.radio(11, 43, compare_ == 1, "NEW VALUE IS < OLD VALUE", 1);
            p.radio(11, 53, compare_ == 2, "NEW VALUE IS = OLD VALUE", 2);
            p.radio(11, 63, compare_ == 3, "NEW VALUE IS != OLD VALUE", 5);
        }
        if (!waiting) p.button(120, 140, 170, 152, "SEARCH", held == 53, base, 0, 1);
        p.button(10, 140, 60, 152, "RESTART", held == 51, base, 0, 1);
        p.button(70, 140, 110, 152, "VIEW", held == 52, base, 0, 1);
        p.text(12, 125, "# OF RESULTS:");
        p.text(97, 125, std::to_string(search ? search->count() : 0));
        return;
    }

    if (mode_ == 2) {
        // Cheatmodeview: four decimal bytes leave no room for the previous value.
        const bool previous = !(size_ == 3 && base_ == 0);
        const auto memory = gui.host().cheatMemory();
        // Columns move right for addresses longer than SNES's six digits.
        const int pad = std::max(memory.addressDigits() - 6, 0);
        const std::string gap(static_cast<std::size_t>(pad), ' ');
        p.text(10, 12, previous ? "ADDR   " + gap + "VALUE     PVALUE" : "ADDR   " + gap + "VALUE");
        p.sunkenBox(5, 20, 171, 108, 167, false);
        const int count = search ? static_cast<int>(search->count()) : 0;
        if (count > 0) {
            p.listHighlight(5, 171, (cursor_ - view_) * kRowHeight + 22, 7, 224);
            const auto entries = search->results(static_cast<std::size_t>(view_), kListRows);
            for (std::size_t i = 0; i < entries.size(); ++i) {
                const std::uint32_t a = entries[i];
                const int y = 24 + kRowHeight * static_cast<int>(i);
                const std::string addr =
                    std::format("{:0{}X}", memory.address(a).value_or(0), memory.addressDigits());
                for (const auto& [dx, dy, color] :
                     {std::tuple{10, y, std::uint8_t{223}}, std::tuple{11, y - 1, green}}) {
                    p.textColor(dx, dy, addr, color);
                    p.textColor(dx + 42 + 6 * pad, dy, format(memory.read(a, search->bytes())),
                                color);
                    if (previous)
                        p.textColor(dx + 102 + 6 * pad, dy, format(search->previous(a)), color);
                }
            }
        }
        p.scrollBar(173, 20, view_, count, kListRows, 89);
        p.button(70, 140, 130, 152, "RETURN", held == 54, base, 0, 1);
        p.button(140, 140, 180, 152, "ADD", held == 55, base, 0, 1);
        return;
    }

    // Cheatmodeadd.
    p.text(5, 20, "ENTER NEW VALUE:");
    p.text(5, 45, "ENTER CHEAT DESCRIPTION:");
    const auto memory = gui.host().cheatMemory();
    p.text(5, 70, memory.snes() ? "PAR CODE EQUIVALENT:" : "CODE EQUIVALENT:");
    // The codes the cheat amounts to, one per byte; GBA, PSX and N64 codes need a wider box.
    std::vector<std::string> codes;
    if (!input_.empty() && !overValue()) {
        const auto value =
            static_cast<std::uint32_t>(std::stoull(input_, nullptr, base_ == 1 ? 16 : 10));
        const auto cheat = emu::ramCheat(memory, entry_, value, size_ + 1, upperOnly_);
        codes = emu::codeEquivalent(memory.system(), cheat, memory.bigEndian());
    }
    const bool wide = memory.addressDigits() > 6;
    p.checkbox(8, 139, upperOnly_, "USE ONLY UPPER BYTE");
    p.sunkenBox(10, 30, 80, 37);
    p.sunkenBox(10, 55, 126, 62);
    p.sunkenBox(10, 80, wide ? 96 : 80, 120);
    p.button(60, 155, 120, 167, "RETURN", held == 56, base, 0, 1);
    p.button(130, 155, 160, 167, "ADD", held == 57, base, 0, 1);
    p.text(5, 130, "MAX VALUE:");
    p.text(71, 130, format(maxValue()));
    valueField(12, 31, box_ == 0 && cursorOn(gui));
    p.textGreen(13, 57, toGuiText(desc_ + (box_ == 1 && cursorOn(gui) ? "_" : "")));
    for (std::size_t b = 0; b < codes.size(); ++b) {
        const int y = 84 + 9 * static_cast<int>(b);
        p.textColor(13, y, codes[b], 223);
        p.textColor(12, y - 1, codes[b], green);
    }
}

void CheatSearchScreen::start(Gui& gui) {
    // CheatCodeSearchInit.
    auto* search = gui.host().cheatSearch();
    if (!search) return;
    search->start(gui.host().cheatMemory(), size_ + 1);
    if (type_ == 1) search->setWaiting();
    input_.clear();
    compare_ = 0;
    mode_ = 1;
}

void CheatSearchScreen::runSearch(Gui& gui) {
    // CheatCodeSearchProcess.
    auto* search = gui.host().cheatSearch();
    if (!search || search->waiting()) return;
    const auto memory = gui.host().cheatMemory();
    if (type_ == 0) {
        if (input_.empty() || overValue()) return;
        search->searchExact(
            memory, static_cast<std::uint32_t>(std::stoull(input_, nullptr, base_ == 1 ? 16 : 10)));
        input_.clear();
    } else {
        search->searchCompare(memory, static_cast<emu::CheatSearch::Compare>(compare_));
    }
    cursor_ = view_ = 0;
}

void CheatSearchScreen::addCheat(Gui& gui) {
    auto* list = gui.host().cheats();
    if (!list || input_.empty() || overValue() || list->size() >= emu::kMaxCheats) return;
    const auto value =
        static_cast<std::uint32_t>(std::stoull(input_, nullptr, base_ == 1 ? 16 : 10));
    auto cheat = emu::ramCheat(gui.host().cheatMemory(), entry_, value, size_ + 1, upperOnly_);
    cheat.description = desc_;
    list->push_back(std::move(cheat));
    gui.host().cheatsChanged();
    input_.clear();
    desc_.clear();
    mode_ = 2;
}

void CheatSearchScreen::click(Gui& gui, int x, int y) {
    const auto button = [&](int x1, int y1, int x2, int y2, int id) {
        if (inArea(x, y, x1, y1, x2, y2)) gui.holdButton(x1, y1, x2, y2, id);
    };
    switch (mode_) {
    case 0:
        for (int i = 0; i < 4; ++i) {
            if (hitsRadio(x, y, 11, 28 + 10 * i)) size_ = i;
        }
        if (hitsRadio(x, y, 11, 73)) base_ = 0;
        if (hitsRadio(x, y, 11, 83)) base_ = 1;
        if (hitsRadio(x, y, 11, 113)) type_ = 0;
        if (hitsRadio(x, y, 11, 123)) type_ = 1;
        button(95, 140, 140, 152, 50);
        break;
    case 1:
        if (type_ == 1) {
            for (int i = 0; i < 4; ++i) {
                if (hitsRadio(x, y, 11, 33 + 10 * i)) compare_ = i;
            }
        }
        button(120, 140, 170, 152, 53);
        button(10, 140, 60, 152, 51);
        button(70, 140, 110, 152, 52);
        break;
    case 2: {
        auto* search = gui.host().cheatSearch();
        const int count = search ? static_cast<int>(search->count()) : 0;
        if (inArea(x, y, 173, 20, 180, 27) && view_ > 0) --view_;
        if (inArea(x, y, 173, 101, 180, 108) && view_ + kListRows < count) ++view_;
        if (inArea(x, y, 5, 23, 171, 21 + kListRows * kRowHeight)) {
            const int index = (y - 22) / kRowHeight + view_;
            if (index < count) cursor_ = index;
        }
        button(70, 140, 130, 152, 54);
        button(140, 140, 180, 152, 55);
        break;
    }
    default:
        if (inArea(x, y, 10, 30, 81, 37)) box_ = 0;
        if (inArea(x, y, 10, 55, 127, 62)) box_ = 1;
        if (hitsCheckbox(x, y, 8, 139)) upperOnly_ = !upperOnly_;
        button(60, 155, 120, 167, 56);
        button(130, 155, 160, 167, 57);
        break;
    }
}

void CheatSearchScreen::buttonReleased(Gui& gui, int button) {
    switch (button) {
    case 50: start(gui); break;
    case 53: runSearch(gui); break;
    case 51: // RESTART
        if (auto* s = gui.host().cheatSearch()) s->reset();
        mode_ = 0;
        break;
    case 52: // VIEW
        mode_ = 2;
        cursor_ = view_ = 0;
        break;
    case 54: mode_ = 1; break; // RETURN
    case 55: {                 // ADD: the highlighted address
        auto* search = gui.host().cheatSearch();
        if (!search || search->count() == 0) break;
        entry_ = search->results(static_cast<std::size_t>(cursor_), 1).front();
        input_.clear();
        desc_.clear();
        box_ = 0;
        mode_ = 3;
        break;
    }
    case 56: mode_ = 2; break; // RETURN
    case 57: addCheat(gui); break;
    default: break;
    }
}

void CheatSearchScreen::type(std::string& field, std::size_t limit, GuiKey key, char character,
                             bool value) const {
    // InsertSearchCharacter: digits (or hex digits) for values, anything for descriptions.
    if (key == GuiKey::Backspace) {
        if (!field.empty()) field.pop_back();
        return;
    }
    if (key != GuiKey::Character || field.size() >= limit) return;
    if (value) {
        const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
        const bool ok =
            std::isdigit(static_cast<unsigned char>(c)) || (base_ == 1 && c >= 'A' && c <= 'F');
        if (ok) field += c;
    } else {
        field += character;
    }
}

void CheatSearchScreen::key(Gui& gui, GuiKey key, char character, char upper) {
    // GUICheatSearchKeys.
    gui.resetFlash();
    auto* search = gui.host().cheatSearch();
    switch (mode_) {
    case 0:
        if (upper >= '1' && upper <= '4') size_ = upper - '1';
        if (upper == 'D') base_ = 0;
        if (upper == 'H') base_ = 1;
        if (upper == 'E') type_ = 0;
        if (upper == 'C') type_ = 1;
        if (key == GuiKey::Enter || upper == 'S') start(gui);
        return;
    case 1:
        if (type_ == 0) {
            if (!(search && search->waiting())) type(input_, 10, key, character, true);
        } else {
            if (upper == 'N' || character == ',') compare_ = 0;
            if (upper == 'E' || character == '.') compare_ = 1;
            if (upper == 'W' || character == '+') compare_ = 2;
            if (upper == 'A') compare_ = 3;
            if (key == GuiKey::Up && compare_ > 0) --compare_;
            if (key == GuiKey::Down && compare_ < 3) ++compare_;
        }
        // The RESTART, VIEW and SEARCH shortcuts work in both search types.
        if (upper == 'R') buttonReleased(gui, 51);
        if (upper == 'V') buttonReleased(gui, 52);
        if (key == GuiKey::Enter || upper == 'S') runSearch(gui);
        return;
    case 2: {
        const int count = search ? static_cast<int>(search->count()) : 0;
        const auto move = [&](int to) {
            if (count == 0) return;
            cursor_ = std::clamp(to, 0, count - 1);
            if (cursor_ < view_) view_ = cursor_;
            if (cursor_ >= view_ + kListRows) view_ = cursor_ - kListRows + 1;
        };
        if (key == GuiKey::Up) move(cursor_ - 1);
        if (key == GuiKey::Down) move(cursor_ + 1);
        if (key == GuiKey::PageUp) move(cursor_ - kListRows);
        if (key == GuiKey::PageDown) move(cursor_ + kListRows);
        if (key == GuiKey::Home) move(0);
        if (key == GuiKey::End) move(count - 1);
        if (upper == 'R') buttonReleased(gui, 54);
        if (key == GuiKey::Enter || upper == 'A') buttonReleased(gui, 55);
        return;
    }
    default:
        if (key == GuiKey::Tab) {
            box_ = 1 - box_;
        } else if (key == GuiKey::Enter) {
            addCheat(gui);
        } else if (box_ == 0) {
            type(input_, 10, key, character, true);
        } else {
            type(desc_, 18, key, character, false);
        }
        return;
    }
}

} // namespace retroz::gui
