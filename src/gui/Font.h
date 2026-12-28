// TrueType text for the high-resolution GUI themes, over stb_truetype: measuring, drawing with
// subpixel positioning and a glyph cache, fitting into a width, and tabular digits.
#pragma once

#include "gui/Raster.h"
#include "gui/Utf8.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::gui {

// The fonts built into retroZ (assets/fonts/).
enum class FontFace : std::uint8_t {
    PlexSansRegular,
    PlexSansMedium,
    PlexSansSemiBold,
    InterRegular, // the library's (src/library/ui/)
    InterMedium,
    InterSemiBold
};
std::span<const std::uint8_t> embeddedFont(FontFace face);

class Font {
public:
    // `ttf` must outlive the font (the embedded fonts do).
    explicit Font(std::span<const std::uint8_t> ttf);
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    bool ok() const;

    // Sizes are the em size in pixels, as in CSS's font-size.
    struct VMetrics {
        float ascent = 0;  // above the baseline, positive
        float descent = 0; // below the baseline, positive
        float lineGap = 0;
    };
    VMetrics metrics(float size) const;

    // The width of a line of text. With `tabular`, every digit is as wide as the widest one.
    // `tracking` is extra space after every character but the last, in pixels (CSS's
    // letter-spacing).
    float measure(std::string_view utf8, float size, bool tabular = false,
                  float tracking = 0) const;

    // Draws a line of text with its baseline at `baseline` (rounded to a whole pixel) and its
    // pen starting at x. Returns the pen position after it.
    float draw(Raster& raster, float x, float baseline, std::string_view utf8, float size,
               Argb color, bool tabular = false, float tracking = 0) const;

    // Text that fits in `maxWidth`: as is, else 1 px smaller (no smaller than `minSize`), else
    // cut with an ellipsis at that size: at the end, or with `keepEnd` at the start.
    struct Fitted {
        std::string text;
        float size = 0;
        float width = 0;
        bool shrunk = false;
        bool cut = false;
    };
    Fitted fit(std::string_view utf8, float size, float maxWidth, float minSize,
               bool tabular = false, float tracking = 0, bool keepEnd = false) const;

    bool hasGlyph(char32_t codepoint) const;

private:
    struct Glyph {
        std::vector<std::uint8_t> bits;
        int width = 0, height = 0, xoff = 0, yoff = 0;
    };
    struct Impl;

    float measure(std::u32string_view text, float size, bool tabular, float tracking) const;
    char32_t displayed(char32_t codepoint) const; // '?' for a glyph the font lacks
    const Glyph& glyph(char32_t codepoint, float size, int subpixel) const;

    std::unique_ptr<Impl> impl_;
};

} // namespace retroz::gui
