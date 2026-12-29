// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Osd.h"

#include "zsnes/ZsnesData.h"

#include <algorithm>
#include <cmath>

namespace retroz::gui {
namespace {

constexpr unsigned kWidth = 256;
constexpr unsigned kHeight = 224;
constexpr std::uint32_t kWhite = 0xFFFFFFFFu;
constexpr std::uint32_t kBlack = 0xFF000000u;

// 5-, 6- and 5-bit RGB565 channels as ZSNES's 16-bit modes showed them.
constexpr std::uint32_t rgb565(unsigned r5, unsigned g6, unsigned b5) {
    return 0xFF000000u | (((r5 << 3u) | (r5 >> 2u)) << 16u) | (((g6 << 2u) | (g6 >> 4u)) << 8u) |
           ((b5 << 3u) | (b5 >> 2u));
}

std::uint32_t* pixel(video::Frame& out, int bufferX, int bufferRow) {
    const int x = bufferX - 16;
    const int y = bufferRow - 1;
    if (x < 0 || y < 0 || x >= static_cast<int>(kWidth) || y >= static_cast<int>(kHeight)) {
        return nullptr;
    }
    return &out.pixels[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)];
}

void put(video::Frame& out, int bufferX, int bufferRow, std::uint32_t color) {
    if (auto* p = pixel(out, bufferX, bufferRow)) *p = color;
}

// Mixes `color` at `share` into whatever the overlay already shows over the game, keeping the
// overlay's own alpha meaningful: new = share * color + (1 - share) * old.
void mix(video::Frame& out, int bufferX, int bufferRow, std::uint32_t color, double share) {
    auto* p = pixel(out, bufferX, bufferRow);
    if (!p) return;
    const double a = static_cast<double>(*p >> 24u) / 255.0;
    const double alpha = share + (1.0 - share) * a;
    const auto channel = [&](unsigned shift) {
        const double c = static_cast<double>((color >> shift) & 0xFFu);
        const double old = static_cast<double>((*p >> shift) & 0xFFu);
        const double v = (share * c + (1.0 - share) * a * old) / alpha;
        return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0, 255.0)));
    };
    const auto a8 = static_cast<std::uint32_t>(std::lround(alpha * 255.0));
    *p = (a8 << 24u) | (channel(16) << 16u) | (channel(8) << 8u) | channel(0);
}

// The "and with clbit, shift right" of OutputText16b: half brightness.
void darken(video::Frame& out, int bufferX, int bufferRow) {
    mix(out, bufferX, bufferRow, kBlack, 0.5);
}

void hline(video::Frame& out, int x, int row, int length, std::uint32_t color) {
    for (int i = 0; i < length; ++i) put(out, x + i, row, color);
}

void vline(video::Frame& out, int x, int row, int length, std::uint32_t color) {
    for (int i = 0; i < length; ++i) put(out, x, row + i, color);
}

void fill(video::Frame& out, int x, int row, int width, int height, std::uint32_t color) {
    for (int j = 0; j < height; ++j) hline(out, x, row + j, width, color);
}

// OutputText16b / OutText16bnt: one 8x8 glyph in a 9x9 cell. A glyph pixel is white (50%
// white when transparent); a pixel down and right of a glyph pixel is darkened.
void glyph8(video::Frame& out, int bufferX, int bufferRow, std::uint8_t index, bool transparent) {
    if (index >= zsnes_data::kGameFont.size() / 8) return; // ZSNES had no glyph there
    const auto row = [&](int r) -> unsigned {
        return r >= 0 && r < 8
                   ? zsnes_data::kGameFont[std::size_t{index} * 8 + static_cast<std::size_t>(r)]
                   : 0u;
    };
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            const bool on = c < 8 && (row(r) & (0x80u >> static_cast<unsigned>(c))) != 0;
            const bool shadow =
                c >= 1 && (row(r - 1) & (0x80u >> static_cast<unsigned>(c - 1))) != 0;
            if (on) {
                if (transparent) {
                    mix(out, bufferX + c, bufferRow + r, kWhite, 0.5);
                } else {
                    put(out, bufferX + c, bufferRow + r, kWhite);
                }
            } else if (shadow) {
                darken(out, bufferX + c, bufferRow + r);
            }
        }
    }
}

// outputchar16b5x5: a GUI-font glyph in opaque white.
void glyph5(video::Frame& out, int bufferX, int bufferRow, std::uint8_t index) {
    if (std::size_t{index} * 5 + 5 > zsnes_data::kFont.size()) return;
    for (int r = 0; r < 5; ++r) {
        const unsigned bits =
            zsnes_data::kFont[std::size_t{index} * 5 + static_cast<std::size_t>(r)];
        for (int c = 0; c < 5; ++c) {
            if (bits & (0x80u >> static_cast<unsigned>(c)))
                put(out, bufferX + c, bufferRow + r, kWhite);
        }
    }
}

std::uint8_t fontIndex(char c) { return zsnes_data::kAsciiToFont[static_cast<unsigned char>(c)]; }

void prepare(video::Frame& out) {
    out.width = kWidth;
    out.height = kHeight;
    out.pixels.assign(std::size_t{kWidth} * kHeight, 0u);
}

// showfps (16-bit): the frames drawn last second, right-aligned before x=48, "/", then the
// expected rate as two digits.
void drawFps(video::Frame& out, unsigned fps, unsigned target, bool transparent) {
    int x = 48;
    unsigned value = fps;
    do {
        x -= 8;
        glyph8(out, x, 208, fontIndex(static_cast<char>('0' + value % 10)), transparent);
        value /= 10;
    } while (value != 0);
    glyph8(out, 48, 208, 0x29, transparent); // '/'
    const unsigned t = std::min(target, 99u);
    glyph8(out, 56, 208, fontIndex(static_cast<char>('0' + t / 10)), transparent);
    glyph8(out, 64, 208, fontIndex(static_cast<char>('0' + t % 10)), transparent);
}

// ClockOutput: hh:mm:ss in the GUI font at the bottom right, optionally on a black box.
void drawClock(video::Frame& out, const Osd::Options& o) {
    if (o.clockBox) fill(out, 223, 215, 49, 7, kBlack);
    int hour = o.hour;
    if (o.twelveHour) {
        if (hour > 12) hour -= 12;
        if (hour == 0) hour = 12;
    }
    const auto two = [&](int x, int value) {
        glyph5(out, x, 216, fontIndex(static_cast<char>('0' + value / 10)));
        glyph5(out, x + 6, 216, fontIndex(static_cast<char>('0' + value % 10)));
    };
    two(224, hour);
    glyph5(out, 236, 216, fontIndex(':'));
    two(242, o.minute);
    glyph5(out, 254, 216, fontIndex(':'));
    two(260, o.second);
}

} // namespace

namespace osd {

void text8(video::Frame& out, int bufferX, int bufferRow, std::string_view text, bool transparent) {
    for (const char c : text) {
        glyph8(out, bufferX, bufferRow, fontIndex(c), transparent);
        bufferX += 8;
    }
}

void text5(video::Frame& out, int bufferX, int bufferRow, std::string_view text) {
    for (const char c : text) {
        glyph5(out, bufferX, bufferRow, fontIndex(c));
        bufferX += 6;
    }
}

video::Frame composite(const video::Frame& base, const video::Frame& overlay) {
    video::Frame out = base;
    if (overlay.width != base.width || overlay.height != base.height) return out;
    for (std::size_t i = 0; i < out.pixels.size(); ++i) {
        const std::uint32_t o = overlay.pixels[i];
        const std::uint32_t a = o >> 24u;
        const auto channel = [&](unsigned shift) {
            const std::uint32_t c = (o >> shift) & 0xFFu;
            const std::uint32_t g = (base.pixels[i] >> shift) & 0xFFu;
            return (c * a + g * (255u - a) + 127u) / 255u;
        };
        out.pixels[i] = 0xFF000000u | (channel(16) << 16u) | (channel(8) << 8u) | channel(0);
    }
    return out;
}

} // namespace osd

void Osd::show(std::string text, unsigned frames) {
    text_ = std::move(text);
    infoShown_ = false;
    frames_ = std::max(frames, 1u);
}

void Osd::showInfo(std::array<std::string, 4> lines, unsigned frames) {
    info_ = std::move(lines);
    text_.clear();
    infoShown_ = true;
    frames_ = std::max(frames, 1u);
}

void Osd::clear() {
    frames_ = 0;
    text_.clear();
    infoShown_ = false;
}

void Osd::frameDrawn() {
    if (frames_ == 0) return;
    --frames_;
    if (frames_ == 0) clear();
}

bool Osd::render(video::Frame& out, const Options& o) const {
    prepare(out);
    const bool any = frames_ > 0 || o.showFps || o.showClock;
    if (!any) return false;
    if (frames_ > 0) {
        if (infoShown_) {
            for (std::size_t i = 0; i < info_.size(); ++i) {
                osd::text5(out, 32, 192 + 8 * static_cast<int>(i), info_[i]);
            }
        } else if (o.smallText) {
            osd::text5(out, 32, 192, text_);
        } else {
            osd::text8(out, 32, 192, text_, o.transparent);
        }
    }
    if (o.showFps) drawFps(out, o.fps, o.fpsTarget, o.transparent);
    if (o.showClock) drawClock(out, o);
    return true;
}

void renderSlotPicker(video::Frame& out, const SlotPickerView& v) {
    prepare(out);
    // The shadow behind the box, then the box: dark blue, lighter every five lines.
    for (int row = 90; row < 160; ++row) {
        for (int x = 80; x < 230; ++x) darken(out, x, row);
    }
    for (int k = 0; k < 80; ++k) {
        const auto level = static_cast<unsigned>(k / 5);
        hline(out, 70, 70 + k, 150, rgb565(level, level, 0x12));
    }
    // Filled boxes for slots that hold a state; the newest in a brighter red.
    for (int i = 0; i < 10; ++i) {
        if (!v.exists[static_cast<std::size_t>(i)]) continue;
        fill(out, 76 + 11 * i, 104, 10, 10, i == v.newest ? rgb565(25, 12, 0) : rgb565(24, 0, 0));
    }
    const int level = std::clamp(v.slot, 0, 99) / 10;
    osd::text8(out, 75, 73, v.loading ? "READING SLOTS" : "PLEASE SELECT", false);
    osd::text8(out, 75, 83, "SAVE STATE SLOT", false);
    osd::text8(out, 75, 93, "SLOT LEVEL:", false);
    osd::text8(out, 171, 93, std::string(1, static_cast<char>('0' + level)), false);
    osd::text8(out, 75, 118, "USE CURSOR KEYS", false);
    osd::text8(out, 75, 128, "TO MOVE AND", false);
    osd::text8(out, 75, 138, "ENTER TO SELECT", false);
    hline(out, 70, 70, 150, kWhite);
    vline(out, 70, 70, 80, kWhite);
    hline(out, 70, 149, 150, kWhite);
    vline(out, 219, 70, 80, kWhite);
    hline(out, 75, 103, 111, kWhite);
    hline(out, 75, 114, 111, kWhite);
    for (int k = 0; k < 11; ++k) vline(out, 75 + 11 * k, 104, 10, kWhite);
    for (int i = 0; i < 10; ++i)
        glyph8(out, 78 + 11 * i, 106, static_cast<std::uint8_t>(i + 1), false);

    // drawbox16b: the cursor, blinking between white and red.
    const std::uint32_t cursor = v.cursorWhite ? kWhite : rgb565(31, 0, 0);
    const int bx = 75 + 11 * (std::clamp(v.slot, 0, 99) % 10);
    hline(out, bx, 103, 12, cursor);
    vline(out, bx, 103, 12, cursor);
    vline(out, bx + 11, 103, 12, cursor);
    hline(out, bx, 114, 12, cursor);

    // GetPicture: a white frame and the slot's picture (black without one).
    fill(out, 75, 9, 66, 58, kWhite);
    fill(out, 76, 10, 64, 56, kBlack);
    if (v.thumbnail && v.thumbnail->width == 64 && v.thumbnail->height == 56) {
        for (int j = 0; j < 56; ++j) {
            for (int i = 0; i < 64; ++i) {
                put(out, 76 + i, 10 + j,
                    0xFF000000u |
                        v.thumbnail->at(static_cast<unsigned>(i), static_cast<unsigned>(j)));
            }
        }
    }
}

} // namespace retroz::gui
