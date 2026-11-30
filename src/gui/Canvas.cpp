// Ports of the ZSNES 1.51 GUI drawing primitives. Copyright (C) 1997-2007 ZSNES Team; C++ port
// for retroZ. GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
#include "gui/Canvas.h"

#include "zsnes/ZsnesData.h"

namespace retroz::gui {
namespace {

constexpr long kVisibleEnd = 224L * kPitch; // first byte past row 223

std::uint8_t glyphFor(char c) { return zsnes_data::kAsciiToFont[static_cast<unsigned char>(c)]; }

} // namespace

void Canvas::box(int x1, int y1, int x2, int y2, std::uint8_t color) {
    const int width = x2 - x1 + 1;
    const int height = y2 - y1 + 1;
    long row = offset(x1, y1);
    for (int r = 0; r < height; ++r, row += kPitch) {
        for (int c = 0; c < width; ++c) set(row + c, color);
    }
}

void Canvas::hline(int x1, int x2, int y, std::uint8_t color) {
    if (x2 < 0 || x1 > 255) return;
    if (x1 < 0) x1 = 0;
    if (x2 > 255) x2 = 255;
    if (y < 0 || y > 223) return;
    const long start = offset(x1, y);
    for (int c = 0; c <= x2 - x1; ++c) set(start + c, color);
}

void Canvas::shadow(int x1, int y1, int x2, int y2) {
    const int width = x2 - x1 + 1;
    const int height = y2 - y1 + 1;
    long row = offset(x1, y1);
    for (int r = 0; r < height; ++r, row += kPitch) {
        for (int c = 0; c < width; ++c) {
            const long p = row + c;
            // ZSNES looks 3 pixels up and left: window colors there turn into their shadow
            // shades, otherwise the background pixel itself is darkened.
            const long q = p - 3 * kPitch - 3;
            const std::uint8_t a = get(q);
            if (a >= 148 && a <= 167) {
                set(q, static_cast<std::uint8_t>(a + 20));
            } else if (a >= 189 && a <= 220) {
                set(q, static_cast<std::uint8_t>(((a - 189) >> 1) + 189));
            } else if (const std::uint8_t b = get(p); b < 32) {
                set(p, static_cast<std::uint8_t>(b + 96));
            }
        }
    }
}

void Canvas::shadow2(long start, int width, int height) {
    for (int r = 0; r < height; ++r, start += kPitch) {
        for (int c = 0; c < width; ++c) {
            const std::uint8_t b = get(start + c);
            if (b < 32) set(start + c, static_cast<std::uint8_t>(b + 96));
        }
    }
}

void Canvas::glyph(long start, std::uint8_t glyphIndex, std::uint8_t color) {
    // GUIoutputchar: 5 rows (cl = 5..1) of 6 columns (ch = 6..1).
    const auto* rows = &zsnes_data::kFont[static_cast<std::size_t>(glyphIndex) * 5];
    long p = start;
    for (int cl = 5; cl >= 1; --cl, ++rows) {
        std::uint8_t bits = *rows;
        for (int ch = 6; ch >= 1; --ch) {
            if (bits & 0x80) set(p, static_cast<std::uint8_t>(color - cl - ch + 1));
            bits = static_cast<std::uint8_t>(bits << 1);
            ++p;
        }
        p += kPitch - 6;
    }
}

void Canvas::menuText(int x, int y, std::string_view text, std::uint8_t color) {
    long p = offset(x, y);
    for (char c : text) {
        glyph(p, glyphFor(c), color);
        p += 6;
    }
}

void Canvas::glyphWindow(long start, std::uint8_t glyphIndex, std::uint8_t color) {
    // GUIoutputcharwin: 5 rows of 5 columns, skipping rows outside the visible buffer.
    const auto* rows = &zsnes_data::kFont[static_cast<std::size_t>(glyphIndex) * 5];
    long p = start;
    for (int row = 0; row < 5; ++row, ++rows) {
        if (p >= 0 && p < kVisibleEnd) {
            std::uint8_t bits = *rows;
            for (int col = 0; col < 5; ++col) {
                if (bits & 0x80) set(p + col, color);
                bits = static_cast<std::uint8_t>(bits << 1);
            }
        }
        p += kPitch;
    }
}

void Canvas::windowText(int x, int y, std::string_view text, std::uint8_t color) {
    const long rowStart = offset(0, y);
    int edx = x;
    for (char c : text) {
        if (edx >= -8 && edx <= 255) glyphWindow(rowStart + edx, glyphFor(c), color);
        edx += 6;
    }
}

void Canvas::underline(int x, int y) {
    if (x < -8 || x > 255) return;
    const long p = offset(x, y) + 5 * kPitch;
    for (int i = -1; i <= 3; ++i) set(p + i, 232);
}

void Canvas::icon(int x, int y, std::span<const std::uint8_t, 100> data, int colorAdd) {
    if (x < -9 || x >= 256) return;
    long p = offset(x, y);
    const auto add = static_cast<std::uint8_t>(colorAdd);
    for (int row = 0; row < 10; ++row, p += kPitch) {
        if (p < 0 || p >= kVisibleEnd) continue;
        for (int col = 0; col < 10; ++col) {
            std::uint8_t v =
                data[static_cast<std::size_t>(row) * 10 + static_cast<std::size_t>(col)];
            if (v == 0) continue;
            if (v > 189) {
                v = static_cast<std::uint8_t>(v - add - 1);
            } else if (add != 0) {
                v = static_cast<std::uint8_t>(v + 1);
            }
            set(p + col, v);
        }
    }
}

void Canvas::slideBar(int x, int y, int barSize, int startY, int endY, int colorAdd) {
    if (x < -10 || x > 256 || barSize <= 0) return;
    const long top = 0;
    const long bottom = kVisibleEnd - 16;
    const auto c = static_cast<std::uint8_t>(colorAdd);
    auto col = [c](int base) { return static_cast<std::uint8_t>(base - c); };

    long p = offset(x, y);
    bool filled = false;
    int edx = startY;
    int ecx = endY - 1;
    for (int remaining = barSize; remaining > 0; --remaining, p += kPitch, --ecx, --edx) {
        const bool visible = p >= top && p <= bottom;
        std::array<std::uint8_t, 8> row{};
        if (edx == 0) { // top of the thumb
            row = {col(202), col(204), col(204), col(204), col(204), col(204), col(204), col(204)};
            filled = true;
        } else if (ecx == 0) { // bottom of the thumb
            row = {col(196), col(196), col(196), col(196), col(196), col(196), col(196), col(198)};
            filled = false;
        } else if (filled) {
            row = {col(202), col(200), col(200), col(200), col(200), col(200), col(200), col(198)};
        } else { // empty track
            row = {col(197), col(195), col(194), col(193), col(193), col(194), col(195), col(197)};
        }
        if (visible) {
            for (int i = 0; i < 8; ++i) set(p + i, row[static_cast<std::size_t>(i)]);
        }
    }
}

void Canvas::mousePointer(int x, int y, bool shadow) {
    long p = offset(x, y);
    const auto& ptr = zsnes_data::kMousePointer;
    for (int row = 0; row < 8; ++row, p += kPitch - 8) {
        for (int col = 0; col < 8; ++col, ++p) {
            const std::uint8_t v =
                ptr[static_cast<std::size_t>(row) * 8 + static_cast<std::size_t>(col)];
            if (v == 0) continue;
            if (shadow) {
                // The shadow lands further away on the background than on windows, faking
                // depth: (+8, +10) over the background, (+3, +4) over grey and the menu bar,
                // (+5, +7) over window colors.
                const long far = p + kPitch * 10 + 8;
                const long nearPos = p + kPitch * 4 + 3;
                const long mid = p + kPitch * 7 + 5;
                if (const std::uint8_t b = get(far); b < 32) {
                    set(far, static_cast<std::uint8_t>(b + 96));
                } else if (const std::uint8_t n = get(nearPos); n >= 32 && n <= 63) {
                    set(nearPos, static_cast<std::uint8_t>(((n - 32) >> 1) + 32));
                } else if ((n & 0xF0) == 64) {
                    set(nearPos, static_cast<std::uint8_t>(n + 16));
                } else if (const std::uint8_t m = get(mid); m >= 148 && m <= 167) {
                    set(mid, static_cast<std::uint8_t>(m + 20));
                } else if (m >= 189 && m <= 220) {
                    set(mid, static_cast<std::uint8_t>(((m - 189) >> 1) + 189));
                }
            }
            set(p, static_cast<std::uint8_t>(v + 88));
        }
    }
}

std::string toGuiText(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        if (lead < 0x80) {
            out.push_back(static_cast<char>(lead));
            ++i;
            continue;
        }
        int length = 0;
        char32_t cp = 0;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
            cp = lead & 0x1Fu;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            cp = lead & 0x0Fu;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            cp = lead & 0x07u;
        } else {
            out.push_back('?'); // stray continuation byte
            ++i;
            continue;
        }
        bool valid = i + static_cast<std::size_t>(length) <= utf8.size();
        for (int k = 1; valid && k < length; ++k) {
            const auto cont = static_cast<unsigned char>(utf8[i + static_cast<std::size_t>(k)]);
            if ((cont & 0xC0) != 0x80) {
                valid = false;
            } else {
                cp = (cp << 6) | (cont & 0x3Fu);
            }
        }
        if (valid && cp >= 0xFF61 && cp <= 0xFF9F) {
            out.push_back(static_cast<char>(0xA1 + (cp - 0xFF61))); // halfwidth katakana
        } else {
            out.push_back('?');
        }
        i += valid ? static_cast<std::size_t>(length) : 1;
    }
    return out;
}

} // namespace retroz::gui
