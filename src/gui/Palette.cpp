// Port of ZSNES 1.51's GUISetPal16 (src/gui/gui.asm). Copyright (C) 1997-2007 ZSNES Team; C++
// port for retroZ. GPL-2.0-only (see assets/zsnes/PROVENANCE.md).
//
// The arithmetic deliberately mirrors the original register widths: 8-bit adds wrap, some
// fields overflow into their neighbours (the 32..63 grey ramp sets the low red and green bits),
// and the gradient helpers update only the low byte of 16-bit variables. That is what ZSNES
// actually put on screen, so it is reproduced rather than "fixed".
#include "gui/Palette.h"

namespace retroz::gui {
namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;

u8 add8(unsigned a, unsigned b) { return static_cast<u8>(a + b); }

// TRVal/TGVal/TBVal and TRVali/TGVali/TBVali: 16-bit variables that ZSNES sometimes writes a
// byte at a time.
struct Gradient {
    u16 r = 0, g = 0, b = 0;
    u16 ri = 0, gi = 0, bi = 0;

    static void setLow(u16& word, u8 value) { word = static_cast<u16>((word & 0xFF00u) | value); }
    void set(u8 nr, u8 ng, u8 nb) {
        setLow(r, nr);
        setLow(g, ng);
        setLow(b, nb);
    }
    void setStep(u8 step) {
        setLow(ri, step);
        setLow(gi, step);
        setLow(bi, step);
    }
    // DecPalVal: subtract the step, clamping at zero.
    void dec() {
        r = static_cast<u16>(r - ri);
        g = static_cast<u16>(g - gi);
        b = static_cast<u16>(b - bi);
        if (r & 0x8000u) r = 0;
        if (g & 0x8000u) g = 0;
        if (b & 0x8000u) b = 0;
    }
};

// GUIPal16b: 6-bit red/blue are halved into RGB565, green keeps 6 bits (16-bit arithmetic).
u16 pal16b(u16 r, u16 g, u16 b) {
    u16 ax = static_cast<u16>(static_cast<u16>(r >> 1) << 11);
    ax = static_cast<u16>(ax | static_cast<u16>(g << 5));
    ax = static_cast<u16>(ax | static_cast<u16>(b >> 1));
    return ax;
}

} // namespace

std::array<std::uint16_t, 256> buildPalette565(const GuiColors& colors) {
    std::array<u16, 256> pal{};

    // Fixed color scale 1..31: grey tinted by the background color.
    pal[0] = 0;
    for (unsigned bl = 1; bl < 32; ++bl) {
        u32 ecx = static_cast<u32>(add8(bl, colors.backgroundR) >> 1) << 11;
        ecx |= static_cast<u32>(add8(bl, colors.backgroundG)) << 5;
        ecx |= static_cast<u32>(add8(bl, colors.backgroundB)) >> 1;
        pal[bl] = static_cast<u16>(ecx);
    }

    // Grey scale 32..63 (VGA values 64..126; the overflow sets the low red/green bits).
    for (unsigned bl = 32; bl < 64; ++bl) {
        const u8 al = add8(bl, bl);
        u32 ecx = static_cast<u32>(al >> 1) << 11;
        ecx |= static_cast<u32>(al) << 5;
        ecx |= static_cast<u32>(al >> 1);
        pal[bl] = static_cast<u16>(ecx);
    }

    // Background shadow 96..127: three quarters of the fixed scale.
    auto threeQuarters = [](unsigned bl, u8 add) {
        const u8 al = add8(bl, add);
        const u8 tripled = add8(add8(al, al), al);
        return static_cast<u8>(tripled >> 2);
    };
    for (unsigned bl = 0; bl < 32; ++bl) {
        u32 ecx = static_cast<u32>(threeQuarters(bl, colors.backgroundR) >> 1);
        ecx <<= 6;
        ecx |= threeQuarters(bl, colors.backgroundG);
        ecx <<= 5;
        ecx |= static_cast<u32>(threeQuarters(bl, colors.backgroundB) >> 1);
        pal[96 + bl] = static_cast<u16>(ecx);
    }

    // Menu bar / title gradient 64..71.
    Gradient t;
    t.set(colors.titleR, colors.titleG, colors.titleB);
    auto stepFor = [](u16& value, u16& step) {
        u16 ax = static_cast<u16>(value + 1);
        ax = static_cast<u16>(ax >> 3);
        step = ax;
        ax = static_cast<u16>(ax << 3);
        value = static_cast<u16>(value + ax);
    };
    stepFor(t.r, t.ri);
    stepFor(t.g, t.gi);
    stepFor(t.b, t.bi);
    for (unsigned i = 64; i <= 71; ++i) {
        pal[i] = pal16b(t.r, t.g, t.b);
        if (i != 71) t.dec();
    }

    pal[72] = pal16b(40, 0, 20);
    pal[73] = pal16b(34, 0, 21);
    pal[80] = pal16b(0, 10, 28);
    pal[81] = pal16b(0, 10, 27);
    pal[82] = pal16b(0, 10, 25);
    pal[83] = pal16b(0, 9, 24);
    pal[84] = pal16b(0, 8, 22);
    pal[85] = pal16b(0, 7, 20);
    pal[86] = pal16b(0, 6, 18);
    pal[87] = pal16b(0, 5, 15);
    pal[88] = pal16b(20, 0, 10);
    pal[89] = pal16b(17, 0, 10);

    // Orange scale 128..147 (the mouse pointer).
    {
        u8 bh = 0;
        u8 ah = 0;
        for (unsigned i = 128; i < 148; ++i) {
            bh = add8(bh, 2);
            ah = add8(ah, 1);
            u32 edx = (0x1Fu << 6) | bh;
            edx <<= 5;
            edx |= static_cast<u32>(ah >> 1);
            pal[i] = static_cast<u16>(edx);
        }
    }

    // Window colors 148..167: three depth levels of five shades each, darkest first.
    Gradient w = t; // ZSNES reuses the same variables, so their high bytes carry over
    auto windowLevel = [&](int level) {
        w.set(add8(colors.windowR, colors.windowR), add8(colors.windowG, colors.windowG),
              add8(colors.windowB, colors.windowB));
        w.setStep(4);
        if (level > 0) {
            // The 16-bit build darkens deeper levels by a quarter / a half (byte arithmetic).
            const int shift = level == 1 ? 2 : 1;
            auto darken = [shift](u16& word) {
                const auto lo = static_cast<u8>(word & 0xFFu);
                Gradient::setLow(word, static_cast<u8>(lo - (lo >> shift)));
            };
            darken(w.r);
            darken(w.g);
            darken(w.b);
        }
        const unsigned top = 152 + 5 * static_cast<unsigned>(level);
        for (unsigned k = 0; k < 5; ++k) {
            pal[top - k] = pal16b(w.r, w.g, w.b);
            if (k != 4) w.dec();
        }
    };
    windowLevel(0);
    windowLevel(1);
    windowLevel(2);
    pal[163] = pal16b(40, 40, 0);
    pal[164] = pal16b(30, 30, 0);
    pal[165] = pal16b(50, 0, 0);
    pal[166] = pal16b(35, 0, 0);
    pal[167] = pal16b(0, 0, 0);

    // Window colors in shadow 168..187.
    auto shadowLevel = [&](int level) {
        w.set(colors.windowR, colors.windowG, colors.windowB);
        w.setStep(2);
        for (int d = 0; d < level * 2; ++d) w.dec();
        const unsigned top = 172 + 5 * static_cast<unsigned>(level);
        for (unsigned k = 0; k < 5; ++k) {
            pal[top - k] = pal16b(w.r, w.g, w.b);
            if (k != 4) w.dec();
        }
    };
    shadowLevel(0);
    shadowLevel(1);
    shadowLevel(2);
    pal[183] = pal16b(20, 20, 0);
    pal[184] = pal16b(15, 15, 0);
    pal[185] = pal16b(25, 0, 0);
    pal[186] = pal16b(17, 0, 0);
    pal[187] = pal16b(0, 0, 0);

    // Grey scale 2 (189..252; 221 and up are overwritten below).
    for (unsigned bl = 0; bl < 64; ++bl) {
        u8 al = add8(bl, bl);
        const auto ah = static_cast<u8>(bl >> 1);
        al = static_cast<u8>(al - ah);
        u32 edx = static_cast<u32>(al >> 1);
        edx <<= 6;
        edx |= al;
        edx <<= 5;
        const u8 blue = static_cast<u8>(add8(al, ah) >> 1);
        edx |= blue;
        pal[189 + bl] = static_cast<u16>(edx);
    }

    pal[221] = pal16b(0, 55, 0);
    pal[222] = pal16b(0, 45, 0);
    pal[223] = pal16b(0, 25, 0);
    pal[224] = pal16b(40, 0, 20);
    pal[225] = pal16b(32, 0, 15);
    pal[226] = pal16b(20, 0, 10);
    pal[227] = pal16b(16, 0, 7);
    pal[228] = pal16b(45, 45, 50);
    pal[229] = pal16b(40, 40, 45);
    pal[230] = pal16b(35, 35, 40);
    pal[231] = pal16b(30, 30, 35);
    pal[232] = pal16b(35, 15, 15);
    pal[233] = pal16b(50, 12, 60);
    pal[234] = pal16b(30, 14, 60);
    pal[235] = pal16b(12, 60, 25);
    pal[236] = pal16b(14, 42, 25);
    pal[237] = pal16b(60, 20, 25);
    pal[238] = pal16b(42, 20, 25);
    return pal;
}

std::uint32_t rgb565ToXrgb8888(std::uint16_t c) {
    const std::uint32_t r = (c >> 11) & 0x1Fu;
    const std::uint32_t g = (c >> 5) & 0x3Fu;
    const std::uint32_t b = c & 0x1Fu;
    const std::uint32_t r8 = (r << 3) | (r >> 2);
    const std::uint32_t g8 = (g << 2) | (g >> 4);
    const std::uint32_t b8 = (b << 3) | (b >> 2);
    return 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
}

std::array<std::uint32_t, 256> toXrgb8888(const std::array<std::uint16_t, 256>& palette565) {
    std::array<std::uint32_t, 256> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = rgb565ToXrgb8888(palette565[i]);
    return out;
}

} // namespace retroz::gui
