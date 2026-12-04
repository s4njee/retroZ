#include "gui/Font.h"

#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace retroz::gui {
namespace {

constexpr int kSubpixels = 4; // horizontal glyph positions per pixel

bool isDigit(char32_t c) { return c >= U'0' && c <= U'9'; }

} // namespace

struct Font::Impl {
    stbtt_fontinfo info{};
    bool ok = false;
    mutable std::unordered_map<std::uint64_t, Glyph> cache;
};

Font::Font(std::span<const std::uint8_t> ttf) : impl_(std::make_unique<Impl>()) {
    impl_->ok = !ttf.empty() && stbtt_InitFont(&impl_->info, ttf.data(),
                                               stbtt_GetFontOffsetForIndex(ttf.data(), 0)) != 0;
}

Font::~Font() = default;

bool Font::ok() const { return impl_->ok; }

Font::VMetrics Font::metrics(float size) const {
    if (!ok()) return {};
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&impl_->info, &ascent, &descent, &gap);
    const float scale = stbtt_ScaleForMappingEmToPixels(&impl_->info, size);
    return {static_cast<float>(ascent) * scale, static_cast<float>(-descent) * scale,
            static_cast<float>(gap) * scale};
}

bool Font::hasGlyph(char32_t codepoint) const {
    return ok() && stbtt_FindGlyphIndex(&impl_->info, static_cast<int>(codepoint)) != 0;
}

char32_t Font::displayed(char32_t codepoint) const {
    return hasGlyph(codepoint) ? codepoint : U'?';
}

float Font::measure(std::string_view utf8, float size, bool tabular, float tracking) const {
    return measure(decodeUtf8(utf8), size, tabular, tracking);
}

float Font::measure(std::u32string_view text, float size, bool tabular, float tracking) const {
    if (!ok()) return 0;
    const auto* info = &impl_->info;
    const float scale = stbtt_ScaleForMappingEmToPixels(info, size);
    int digitAdvance = 0;
    if (tabular) {
        for (char32_t d = U'0'; d <= U'9'; ++d) {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(info, static_cast<int>(d), &adv, &lsb);
            digitAdvance = std::max(digitAdvance, adv);
        }
    }
    float width = 0;
    char32_t previous = 0;
    for (char32_t raw : text) {
        const char32_t c = displayed(raw);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(info, static_cast<int>(c), &adv, &lsb);
        if (tabular && isDigit(c)) adv = digitAdvance;
        if (previous != 0 && !(tabular && (isDigit(c) || isDigit(previous)))) {
            width += static_cast<float>(stbtt_GetCodepointKernAdvance(
                         info, static_cast<int>(previous), static_cast<int>(c))) *
                     scale;
        }
        if (previous != 0) width += tracking;
        width += static_cast<float>(adv) * scale;
        previous = c;
    }
    return width;
}

const Font::Glyph& Font::glyph(char32_t codepoint, float size, int subpixel) const {
    const auto sizeKey = static_cast<std::uint64_t>(std::lround(size * 64.0f));
    const std::uint64_t key = static_cast<std::uint64_t>(codepoint) | (sizeKey << 21u) |
                              (static_cast<std::uint64_t>(subpixel) << 50u);
    auto [it, inserted] = impl_->cache.try_emplace(key);
    if (!inserted) return it->second;
    Glyph& g = it->second;
    const auto* info = &impl_->info;
    const float scale = stbtt_ScaleForMappingEmToPixels(info, size);
    const float shift = static_cast<float>(subpixel) / kSubpixels;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBoxSubpixel(info, static_cast<int>(codepoint), scale, scale, shift,
                                        0.0f, &x0, &y0, &x1, &y1);
    g.width = std::max(0, x1 - x0);
    g.height = std::max(0, y1 - y0);
    g.xoff = x0;
    g.yoff = y0;
    g.bits.assign(static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height), 0);
    if (g.width > 0 && g.height > 0) {
        stbtt_MakeCodepointBitmapSubpixel(info, g.bits.data(), g.width, g.height, g.width, scale,
                                          scale, shift, 0.0f, static_cast<int>(codepoint));
    }
    return g;
}

float Font::draw(Raster& raster, float x, float baseline, std::string_view utf8, float size,
                 Argb color, bool tabular, float tracking) const {
    if (!ok()) return x;
    const auto* info = &impl_->info;
    const float scale = stbtt_ScaleForMappingEmToPixels(info, size);
    const int base = static_cast<int>(std::lround(baseline));
    int digitAdvance = 0;
    if (tabular) {
        for (char32_t d = U'0'; d <= U'9'; ++d) {
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(info, static_cast<int>(d), &adv, &lsb);
            digitAdvance = std::max(digitAdvance, adv);
        }
    }
    float pen = x;
    char32_t previous = 0;
    for (char32_t raw : decodeUtf8(utf8)) {
        const char32_t c = displayed(raw);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(info, static_cast<int>(c), &adv, &lsb);
        float inset = 0; // a tabular digit is centred in the widest digit's width
        if (tabular && isDigit(c)) {
            inset = static_cast<float>(digitAdvance - adv) * scale * 0.5f;
            adv = digitAdvance;
        }
        if (previous != 0 && !(tabular && (isDigit(c) || isDigit(previous)))) {
            pen += static_cast<float>(stbtt_GetCodepointKernAdvance(
                       info, static_cast<int>(previous), static_cast<int>(c))) *
                   scale;
        }
        if (previous != 0) pen += tracking;
        const float gx = pen + inset;
        const float whole = std::floor(gx);
        const int subpixel = std::min(kSubpixels - 1, static_cast<int>((gx - whole) * kSubpixels));
        const Glyph& g = glyph(c, size, subpixel);
        raster.mask(static_cast<int>(whole) + g.xoff, base + g.yoff, g.bits.data(), g.width,
                    g.height, g.width, color);
        pen += static_cast<float>(adv) * scale;
        previous = c;
    }
    return pen;
}

Font::Fitted Font::fit(std::string_view utf8, float size, float maxWidth, float minSize,
                       bool tabular, float tracking, bool keepEnd) const {
    Fitted f;
    f.text = std::string(utf8);
    f.size = size;
    f.width = measure(utf8, size, tabular, tracking);
    if (f.width <= maxWidth) return f;
    const float smaller = std::max(minSize, size - 1.0f);
    if (smaller < size) {
        f.size = smaller;
        f.shrunk = true;
        f.width = measure(utf8, smaller, tabular, tracking);
        if (f.width <= maxWidth) return f;
    }
    // Cut at that size, keeping as much as fits beside the ellipsis.
    const std::u32string ellipsis = hasGlyph(U'…') ? U"…" : U"...";
    std::u32string text = decodeUtf8(utf8);
    while (!text.empty()) {
        if (keepEnd) {
            text.erase(text.begin());
            while (!text.empty() && text.front() == U' ') text.erase(text.begin());
        } else {
            text.pop_back();
            while (!text.empty() && text.back() == U' ') text.pop_back();
        }
        const std::u32string candidate = keepEnd ? ellipsis + text : text + ellipsis;
        const float w = measure(std::u32string_view(candidate), f.size, tabular, tracking);
        if (w <= maxWidth) {
            f.text = encodeUtf8(candidate);
            f.width = w;
            f.cut = true;
            return f;
        }
    }
    f.text.clear();
    f.width = 0;
    f.cut = true;
    return f;
}

} // namespace retroz::gui
