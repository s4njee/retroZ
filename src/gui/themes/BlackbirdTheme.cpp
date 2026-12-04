#include "gui/themes/BlackbirdTheme.h"

#include "gui/LabelCase.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace retroz::gui {
namespace bb = blackbird;

namespace {

// Plex Sans's capital height, as a fraction of the em: text is centred on its capitals.
constexpr float kCapHeight = 0.698f;

// ZSNES's 6-unit text cells. A ZSNES text at (x, y) has its glyphs' top-left at (x-1, y-1)
// and is five rows tall, so its centre is 1.5 units below y.
constexpr float kCell = 6.0f;
constexpr float kTextCenter = 1.5f;

// A translucent color composited onto an opaque one. Blackbird's menus and toasts are slightly
// translucent for a blurred backdrop, which the chrome doesn't have; drawn opaque, they hide
// the shadow under them.
Argb over(Argb top, Argb under) {
    const Argb a = top >> 24;
    Argb out = 0xFF000000u;
    for (const unsigned shift : {16u, 8u, 0u}) {
        const Argb t = (top >> shift) & 0xFFu;
        const Argb u = (under >> shift) & 0xFFu;
        out |= ((t * a + u * (255 - a) + 127) / 255) << shift;
    }
    return out;
}

Argb lerp(Argb from, Argb to, int step, int steps) {
    const auto channel = [&](unsigned shift) {
        const int a = static_cast<int>((from >> shift) & 0xFFu);
        const int b = static_cast<int>((to >> shift) & 0xFFu);
        return static_cast<Argb>(a + (b - a) * step / steps) << shift;
    };
    return 0xFF000000u | channel(16) | channel(8) | channel(0);
}

std::string asciiUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}

// A text cut into columns where ZSNES's monospace layout lines things up with runs of
// spaces ("RUN  [ESC]", "SYS FILE      REGION"). Each piece keeps its ZSNES column, so the
// columns still line up in a proportional font. Positions count characters.
struct Piece {
    std::string text;
    int start = 0;           // its column
    int end = 0;             // where its room ends
    bool rightAlign = false; // padded on the left: a number right-aligned in its room
};

std::vector<Piece> piecesOf(std::string_view utf8, int room) {
    const std::u32string s = decodeUtf8(utf8);
    const int n = static_cast<int>(s.size());
    std::vector<Piece> pieces;
    int i = 0;
    while (i < n) {
        const int spacesFrom = i;
        while (i < n && s[static_cast<std::size_t>(i)] == U' ') ++i;
        if (i == n) break;
        const int start = i;
        // A piece runs until two spaces in a row (or the end).
        while (i < n && !(s[static_cast<std::size_t>(i)] == U' ' &&
                          (i + 1 == n || s[static_cast<std::size_t>(i) + 1] == U' '))) {
            ++i;
        }
        Piece p;
        p.text = encodeUtf8(
            s.substr(static_cast<std::size_t>(start), static_cast<std::size_t>(i - start)));
        p.start = start;
        p.end = i;
        p.rightAlign = pieces.empty() && start > 0 && spacesFrom == 0;
        if (p.rightAlign) p.start = 0;
        pieces.push_back(std::move(p));
    }
    // Each piece may use the room up to the next one (less a space), the last up to `room`.
    for (std::size_t k = 0; k < pieces.size(); ++k) {
        if (pieces[k].rightAlign) continue;
        pieces[k].end =
            k + 1 < pieces.size() ? pieces[k + 1].start - 1 : std::max(pieces[k].end, room);
    }
    return pieces;
}

} // namespace

// --- The painter ------------------------------------------------------------------------------

class BlackbirdPainter final : public Painter {
public:
    BlackbirdPainter(BlackbirdTheme& theme, const WindowStyle& style)
        : Painter(style), t_(theme), c_(theme.colors()), a_(theme.accent()) {}

protected:
    void drawText(int x, int y, GuiText s, Ink ink, const TextOptions& options) override;
    void drawMarker(int x1, int y1, int x2, int y2) override;
    void drawCursorBar(int x1, int x2, int y, int rows) override;
    void drawButton(int x1, int y1, int x2, int y2, GuiText label, bool pressed, ButtonTone tone,
                    int dx, int dy) override;
    void drawCheckbox(int x, int y, bool checked, GuiText label, int underlinePos,
                      bool enabled) override;
    void drawRadio(int x, int y, bool selected, GuiText label, int underlinePos,
                   bool enabled) override;
    void drawSlider(int minX, int width, int y, int position, GuiText valueText) override;
    void drawSunkenBox(int x1, int y1, int x2, int y2, bool rightBorder, bool focused) override;
    void drawFieldText(int x, int y, GuiText value, int visibleChars, bool cursorVisible) override;
    void drawKeyField(int x, int y, GuiText keyName, bool bordered) override;
    void drawScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                       bool downHeld) override;
    void drawTabs(std::span<const std::string_view> labels, int active) override;

private:
    float X(float x) const { return static_cast<float>(style_.x) + x; }
    float Y(float y) const { return static_cast<float>(style_.y) + y; }
    RectF rect(float x, float y, float w, float h) const { return t_.snapped(X(x), Y(y), w, h); }
    Argb inkColor(Ink ink) const;

    BlackbirdTheme& t_;
    const bb::Colors& c_;
    const bb::Accent& a_;
};

Argb BlackbirdPainter::inkColor(Ink ink) const {
    switch (ink) {
    case Ink::Label: return c_.textSecondary;
    case Ink::Heading: return c_.textDim;
    case Ink::Value: return c_.textBody;
    case Ink::Disabled: return c_.stateDisabled;
    case Ink::Error: return c_.statusError;
    }
    return c_.textBody;
}

void BlackbirdPainter::drawText(int x, int y, GuiText s, Ink ink, const TextOptions& options) {
    const bool heading = ink == Ink::Heading;
    const bb::TextStyle& style = heading ? bb::kConsoleCaption : bb::kConsoleControl;
    const Argb color = inkColor(ink);
    const int length = static_cast<int>(utf8Length(s.view()));
    const int room = options.maxChars >= 0 ? options.maxChars : length;
    const float left = static_cast<float>(x) - 1;
    const float centerY = Y(static_cast<float>(y) + kTextCenter);

    // A long path keeps its end; anything else is fitted from the start.
    if (options.keepEnd || options.dots) {
        t_.text(s.view(), X(left), centerY, style, color, kCell * static_cast<float>(room),
                BlackbirdTheme::Align::Left, ink == Ink::Value, options.keepEnd);
        return;
    }
    const auto pieces = piecesOf(s.view(), room);
    for (const Piece& p : pieces) {
        std::string shown = p.text;
        if (heading) {
            shown = asciiUpper(shown);
            if (&p == &pieces.back() && shown.ends_with(':')) shown.pop_back();
        } else if (s.isLabel()) {
            shown = sentenceCase(shown);
        }
        const float slot = kCell * static_cast<float>(p.end - p.start);
        const auto drawn =
            t_.text(shown, X(left + kCell * static_cast<float>(p.start)), centerY, style, color,
                    slot, p.rightAlign ? BlackbirdTheme::Align::Right : BlackbirdTheme::Align::Left,
                    ink == Ink::Value);
        // The shortcut letter, underlined at its index, when the text wasn't cut.
        const int u = options.underline - p.start;
        if (options.underline >= 0 && !p.rightAlign && u >= 0 && drawn.text == shown &&
            static_cast<std::size_t>(u) < utf8Length(shown)) {
            const Font& f = t_.font(style.weight);
            const float tracking = style.tracking * drawn.size;
            const float before = u == 0
                                     ? 0.0f
                                     : f.measure(utf8Substr(shown, 0, static_cast<std::size_t>(u)),
                                                 drawn.size, false, tracking) +
                                           tracking;
            const float letter = f.measure(utf8Substr(shown, static_cast<std::size_t>(u), 1),
                                           drawn.size, false, tracking);
            const float base = t_.baseline(centerY, drawn.size);
            const int line = t_.lineWidth();
            const int uy = static_cast<int>(std::lround(base + t_.dp(2)));
            const int ux0 = static_cast<int>(std::lround(drawn.left + before));
            const int ux1 = static_cast<int>(std::lround(drawn.left + before + letter)) - 1;
            for (int k = 0; k < line; ++k) t_.raster().hline(ux0, ux1, uy + k, color);
        }
    }
}

void BlackbirdPainter::drawMarker(int x1, int y1, int x2, int y2) {
    // ZSNES fills a red box one unit around the chosen button; Blackbird rings the button.
    const auto fx1 = static_cast<float>(x1);
    const auto fy1 = static_cast<float>(y1);
    t_.focusRing(
        rect(fx1 + 1, fy1 + 1, static_cast<float>(x2) + 1 - fx1, static_cast<float>(y2) - 1 - fy1),
        bb::kRadiusControl);
}

void BlackbirdPainter::drawCursorBar(int x1, int x2, int y, int rows) {
    const RectF r = rect(static_cast<float>(x1), static_cast<float>(y),
                         static_cast<float>(x2 + 2 - x1), static_cast<float>(rows));
    Raster& raster = t_.raster();
    raster.fillRect(r, a_.accentTintStrong);
    raster.fillRect({r.x, r.y, std::round(t_.dp(2)), r.h}, a_.accent);
}

void BlackbirdPainter::drawButton(int x1, int y1, int x2, int y2, GuiText label, bool pressed,
                                  ButtonTone, int dx, int) {
    // ZSNES fills x1..x2+1 by y1..y2.
    const float w = static_cast<float>(x2 + 2 - x1);
    const float h = static_cast<float>(y2 + 1 - y1);
    const RectF r = rect(static_cast<float>(x1), static_cast<float>(y1), w, h);
    Raster& raster = t_.raster();
    const float radius = t_.dp(bb::kRadiusControl);
    raster.fillRoundRect(r, radius, pressed ? c_.bgControlActive : c_.bgControl);
    raster.strokeRoundRect(r, radius, static_cast<float>(t_.lineWidth()), c_.borderControl);
    const std::string text =
        label.isLabel() ? sentenceCase(label.view()) : std::string(label.view());
    // ZSNES sizes its buttons to their labels and nudges a few with dx; centre the label.
    t_.text(text, X(static_cast<float>(x1) + 1 + static_cast<float>(std::max(dx, 0))),
            Y(static_cast<float>(y1) + h * 0.5f), bb::kConsoleControl,
            pressed ? c_.textPrimary : c_.textBody, w - 2 - static_cast<float>(std::max(dx, 0)),
            BlackbirdTheme::Align::Center);
}

void BlackbirdPainter::drawCheckbox(int x, int y, bool checked, GuiText label, int underlinePos,
                                    bool enabled) {
    // The box covers ZSNES's hit area (x+1..x+6, y+3..y+8), centred on the label's line.
    const RectF box = rect(static_cast<float>(x) + 1, static_cast<float>(y) + 3.5f, 6, 6);
    Raster& raster = t_.raster();
    const float radius = t_.dp(bb::kRadiusChip);
    const Argb edge = enabled ? c_.borderCheck : c_.stateDisabled;
    if (checked) {
        const Argb fill = enabled ? a_.accent : c_.stateDisabled;
        raster.fillRoundRect(box, radius, fill);
        // The check mark, in the box's 12-pixel design.
        const float s = box.w / 12.0f;
        const float w = std::max(1.0f, 1.6f * s);
        const Argb mark = enabled ? a_.onAccent : c_.bgApp;
        raster.strokeSegment(box.x + 3.0f * s, box.y + 6.2f * s, box.x + 5.2f * s, box.y + 8.4f * s,
                             w, mark);
        raster.strokeSegment(box.x + 5.2f * s, box.y + 8.4f * s, box.x + 9.2f * s, box.y + 3.8f * s,
                             w, mark);
    } else {
        raster.strokeRoundRect(box, radius, static_cast<float>(t_.lineWidth()), edge);
    }
    drawText(x + 15, y + 5, label, enabled ? Ink::Label : Ink::Disabled,
             {.underline = underlinePos});
}

void BlackbirdPainter::drawRadio(int x, int y, bool selected, GuiText label, int underlinePos,
                                 bool enabled) {
    // Built from Checkbox's tokens, round (Blackbird has no radio button). It covers ZSNES's hit
    // area (x+1..x+7, y+1..y+7).
    const RectF box = rect(static_cast<float>(x) + 1.5f, static_cast<float>(y) + 1.5f, 6, 6);
    const float cx = box.x + box.w * 0.5f;
    const float cy = box.y + box.h * 0.5f;
    const float radius = box.w * 0.5f;
    Raster& raster = t_.raster();
    if (selected) {
        raster.fillCircle(cx, cy, radius, enabled ? a_.accent : c_.stateDisabled);
        raster.fillCircle(cx, cy, radius * 0.4f, enabled ? a_.onAccent : c_.bgApp);
    } else {
        raster.strokeCircle(cx, cy, radius, static_cast<float>(t_.lineWidth()),
                            enabled ? c_.borderCheck : c_.stateDisabled);
    }
    drawText(x + 15, y + 3, label, enabled ? Ink::Label : Ink::Disabled,
             {.underline = underlinePos});
}

void BlackbirdPainter::drawSlider(int minX, int width, int y, int position, GuiText valueText) {
    // Built from the tokens (Blackbird has no slider): a bg-track groove, the accent up to the
    // knob, and the knob. ZSNES's track is rows y..y+1, its thumb centred at minX+position+1.
    Raster& raster = t_.raster();
    const float cy = t_.px(Y(static_cast<float>(y) + 1));
    const float left = t_.px(X(static_cast<float>(minX)));
    const float right = t_.px(X(static_cast<float>(minX + width + 1)));
    const float knobX = t_.px(X(static_cast<float>(minX + position) + 1));
    const float groove = std::max(2.0f, std::round(t_.dp(4)));
    const float gy = std::round(cy - groove * 0.5f);
    raster.fillRoundRect({left, gy, right - left, groove}, groove * 0.5f, c_.bgTrack);
    raster.fillRoundRect({left, gy, std::max(knobX - left, groove), groove}, groove * 0.5f,
                         a_.accent);
    const float knob = t_.dp(6);
    raster.shadow({knobX - knob, cy - knob + t_.dp(1), 2 * knob, 2 * knob}, knob, t_.dp(2),
                  0x4D000000u);
    raster.fillCircle(knobX, cy, knob, c_.knob);
    if (!t_.dark()) {
        raster.strokeCircle(knobX, cy, knob, static_cast<float>(t_.lineWidth()), c_.borderControl);
    }
    drawText(minX + width + 6, y - 1, valueText, Ink::Value, {});
}

void BlackbirdPainter::drawSunkenBox(int x1, int y1, int x2, int y2, bool rightBorder,
                                     bool focused) {
    // TextField: a bg-panel well with a border-control hairline. ZSNES's box, with its
    // borders, is x1-1..x2+2 by y1-1..y2+1 (without the right border, up to x2+1).
    const auto fx1 = static_cast<float>(x1);
    const auto fy1 = static_cast<float>(y1);
    const float right = static_cast<float>(rightBorder ? x2 + 3 : x2 + 2);
    const RectF r = rect(fx1 - 1, fy1 - 1, right - (fx1 - 1), static_cast<float>(y2) + 2 - fy1);
    Raster& raster = t_.raster();
    const float radius = t_.dp(bb::kRadiusControl);
    raster.fillRoundRect(r, radius, c_.bgPanel);
    raster.strokeRoundRect(r, radius, static_cast<float>(t_.lineWidth()), c_.borderControl);
    if (focused) t_.focusRing(r, bb::kRadiusControl);
}

void BlackbirdPainter::drawFieldText(int x, int y, GuiText value, int visibleChars,
                                     bool cursorVisible) {
    const float centerY = Y(static_cast<float>(y) + kTextCenter);
    const float slot = kCell * static_cast<float>(std::max(visibleChars, 0));
    const auto drawn =
        t_.text(value.view(), X(static_cast<float>(x) - 1), centerY, bb::kConsoleControl,
                c_.textBody, slot, BlackbirdTheme::Align::Left, false, true);
    if (!cursorVisible) return;
    // The caret: a 1-pixel bar the height of the text, after it.
    const float size = t_.size(bb::kConsoleControl);
    const float base = t_.baseline(centerY, size);
    const float top = std::round(base - size * 0.85f);
    const float caretX = std::round(drawn.left + drawn.width + t_.dp(1));
    t_.raster().fillRect(
        {caretX, top, static_cast<float>(t_.lineWidth()), std::round(base + size * 0.2f) - top},
        c_.textPrimary);
}

void BlackbirdPainter::drawKeyField(int x, int y, GuiText keyName, bool bordered) {
    // A small TextField: DDrawBox is x..x+22 by y..y+8, DGOptnsDrawBox2 x..x+20 by y..y+6.
    const float w = bordered ? 23.0f : 21.0f;
    const float h = bordered ? 9.0f : 7.0f;
    const RectF r = rect(static_cast<float>(x), static_cast<float>(y), w, h);
    Raster& raster = t_.raster();
    const float radius = t_.dp(bb::kRadiusChip);
    raster.fillRoundRect(r, radius, c_.bgPanel);
    raster.strokeRoundRect(r, radius, static_cast<float>(t_.lineWidth()), c_.borderControl);
    t_.text(keyName.view(), X(static_cast<float>(x) + 0.5f), Y(static_cast<float>(y) + h * 0.5f),
            bb::kConsoleMeta, c_.textBody, w - 1, BlackbirdTheme::Align::Center);
}

void BlackbirdPainter::drawScrollBar(int x, int y, int barSize, const ScrollMetrics& m, bool upHeld,
                                     bool downHeld) {
    // Built from the tokens (Blackbird has no scroll bar): chevrons for ZSNES's arrows, a
    // bg-track groove and a border-strong thumb, in ZSNES's 8-unit column.
    Raster& raster = t_.raster();
    const float cx = t_.px(X(static_cast<float>(x) + 4));
    const float width = std::round(t_.dp(6));
    const float top = t_.px(Y(static_cast<float>(y) + 8));
    const float bottom = t_.px(Y(static_cast<float>(y + barSize) - 8));
    const float gx = std::round(cx - width * 0.5f);
    raster.fillRoundRect({gx, top, width, bottom - top}, width * 0.5f, c_.bgTrack);
    const float thumbTop = t_.px(Y(static_cast<float>(y + 8 + m.startY)));
    const float thumbBottom = t_.px(Y(static_cast<float>(y + 8 + m.endY)));
    raster.fillRoundRect({gx, thumbTop, width, thumbBottom - thumbTop}, width * 0.5f,
                         c_.borderStrong);
    const float half = t_.dp(3.5f);
    t_.chevron(cx, t_.px(Y(static_cast<float>(y) + 4)), half, true,
               upHeld ? c_.textPrimary : c_.textDim);
    t_.chevron(cx, t_.px(Y(static_cast<float>(y + barSize) - 4)), half, false,
               downHeld ? c_.textPrimary : c_.textDim);
}

void BlackbirdPainter::drawTabs(std::span<const std::string_view> labels, int active) {
    // SegmentedControl in the strip under the title bar (ZSNES's rows 10..22). Each segment
    // covers its ZSNES tab, so clicks land on the same tab.
    Raster& raster = t_.raster();
    const RectF strip = rect(0, 10, static_cast<float>(style_.width + 1), 12);
    raster.fillRect(strip, c_.bgChrome);
    const int line = t_.lineWidth();
    raster.fillRect(
        {strip.x, strip.bottom() - static_cast<float>(line), strip.w, static_cast<float>(line)},
        c_.borderDefault);

    std::vector<float> edges; // segment boundaries in window units
    int minX = 0;
    for (const std::string_view label : labels) {
        edges.push_back(static_cast<float>(minX));
        minX += 8 + 6 * static_cast<int>(utf8Length(label)) + 2;
    }
    edges.push_back(static_cast<float>(minX - 1));
    if (edges.size() < 2) return;
    edges.front() = 3; // inset from the window's edge
    const RectF group = rect(edges.front(), 11.5f, edges.back() - edges.front(), 9);
    const float radius = t_.dp(bb::kRadiusControl);
    raster.fillRoundRect(group, radius, c_.bgControl);
    for (std::size_t i = 0; i + 1 < edges.size(); ++i) {
        const RectF seg = rect(edges[i], 11.5f, edges[i + 1] - edges[i], 9);
        const bool on = static_cast<int>(i) == active;
        if (on) {
            // Clip the selected segment's fill to the group's rounded outline.
            raster.setClip(static_cast<int>(seg.x), static_cast<int>(seg.y),
                           static_cast<int>(seg.right()), static_cast<int>(seg.bottom()));
            raster.fillRoundRect(group, radius, c_.bgControlActive);
            raster.resetClip();
        }
        if (i > 0)
            raster.fillRect({seg.x, seg.y, static_cast<float>(line), seg.h}, c_.borderControl);
        t_.text(sentenceCase(labels[i]), X(edges[i] + 1), Y(16), bb::kConsoleControl,
                on ? c_.textPrimary : c_.textDim, edges[i + 1] - edges[i] - 2,
                BlackbirdTheme::Align::Center);
    }
    raster.strokeRoundRect(group, radius, static_cast<float>(line), c_.borderControl);
}

// --- The theme --------------------------------------------------------------------------------

BlackbirdTheme::BlackbirdTheme(bool dark, config::ThemeAccent accent)
    : dark_(dark), c_(dark ? bb::kDark : bb::kLight),
      a_((dark ? bb::kDarkAccents : bb::kLightAccents)[static_cast<std::size_t>(accent)]),
      regular_(std::make_unique<Font>(embeddedFont(FontFace::PlexSansRegular))),
      medium_(std::make_unique<Font>(embeddedFont(FontFace::PlexSansMedium))),
      semibold_(std::make_unique<Font>(embeddedFont(FontFace::PlexSansSemiBold))) {}

BlackbirdTheme::~BlackbirdTheme() = default;

const Font& BlackbirdTheme::font(int weight) const {
    if (weight >= 600) return *semibold_;
    if (weight >= 500) return *medium_;
    return *regular_;
}

float BlackbirdTheme::baseline(float centerY, float deviceSize) const {
    return px(centerY) + 0.5f * kCapHeight * deviceSize;
}

BlackbirdTheme::Drawn BlackbirdTheme::text(std::string_view utf8, float x, float centerY,
                                           const bb::TextStyle& style, Argb color, float slot,
                                           Align align, bool tabular, bool keepEnd) {
    const Font& f = font(style.weight);
    const float sz = size(style);
    const float tracking = style.tracking * sz;
    const float room = std::max(0.0f, px(slot));
    const auto fitted = f.fit(utf8, sz, room, sz - 1.0f, tabular, tracking, keepEnd);
    float left = px(x);
    if (align == Align::Center) left += (room - fitted.width) * 0.5f;
    if (align == Align::Right) left += room - fitted.width;
    left = std::round(left * 4.0f) / 4.0f; // the font's quarter-pixel positions
    f.draw(raster(), left, baseline(centerY, fitted.size), fitted.text, fitted.size, color, tabular,
           style.tracking * fitted.size);
    return {left, fitted.width, fitted.size, fitted.text};
}

void BlackbirdTheme::focusRing(const RectF& r, float radiusDp) {
    const float offset = std::round(dp(1));
    const float width = std::max(1.0f, std::round(dp(2)));
    const float out = offset + width;
    raster().strokeRoundRect({r.x - out, r.y - out, r.w + 2 * out, r.h + 2 * out},
                             dp(radiusDp) + out, width, a_.accentInk);
}

void BlackbirdTheme::shadow(const RectF& r, float radiusDp, const bb::Shadow& s) {
    // CSS blurs the shadow's edge over its blur radius, half inside and half outside it. The
    // raster's shadow fades out from a rectangle's edge, so start from one inset by half the
    // blur: its inside is hidden under what casts it.
    const float blur = dp(s.blur);
    const float inset = std::min({blur * 0.5f, r.w * 0.5f, r.h * 0.5f});
    raster().shadow(
        {r.x + dp(s.x) + inset, r.y + dp(s.y) + inset, r.w - 2 * inset, r.h - 2 * inset},
        std::max(0.0f, dp(radiusDp) - inset), blur, s.color);
}

void BlackbirdTheme::cross(float cx, float cy, float half, Argb color) {
    const float w = std::max(1.0f, dp(1.4f));
    raster().strokeSegment(cx - half, cy - half, cx + half, cy + half, w, color);
    raster().strokeSegment(cx - half, cy + half, cx + half, cy - half, w, color);
}

void BlackbirdTheme::chevron(float cx, float cy, float half, bool up, Argb color) {
    const float w = std::max(1.0f, dp(1.4f));
    const float dy = (up ? -half : half) * 0.5f;
    raster().strokeSegment(cx - half, cy - dy, cx, cy + dy, w, color);
    raster().strokeSegment(cx, cy + dy, cx + half, cy - dy, w, color);
}

void BlackbirdTheme::beginFrame(video::Frame& surface, float unit) {
    RasterTheme::beginFrame(surface, unit);
    // The paused game dims behind the GUI; without one the backdrop is already bg-canvas. The
    // surface starts clear, so setting it to the scrim is the same as blending it on.
    if (gameShown_) raster().clear(c_.scrim);
}

void BlackbirdTheme::backdropPalette(std::span<std::uint32_t, 256> palette, bool gameShown) {
    // The frozen game in greys under the scrim, or plain bg-canvas without one. Effects (snow,
    // fire, water) keep their colors.
    gameShown_ = gameShown;
    const Argb low = gameShown ? (dark_ ? c_.bgCanvas : c_.textMuted) : c_.bgCanvas;
    const Argb high = gameShown ? (dark_ ? c_.textDim : c_.bgPanel) : c_.bgCanvas;
    for (int i = 0; i < 32; ++i) palette[static_cast<std::size_t>(i)] = lerp(low, high, i, 31);
}

std::unique_ptr<Painter> BlackbirdTheme::window(int x, int y, int width, int height, int depth,
                                                std::string_view title) {
    const WindowStyle style = WindowStyle::forDepth(x, y, width, height, depth);
    // ZSNES's window is x..x+width by y..y+height+9, a 10-unit title bar on top.
    const RectF r = snapped(static_cast<float>(x), static_cast<float>(y),
                            static_cast<float>(width + 1), static_cast<float>(height + 10));
    const float band = std::round(px(static_cast<float>(y) + 10)) - r.y;
    const float radius = dp(bb::kRadiusPanel);
    const float line = static_cast<float>(lineWidth());
    Raster& ra = raster();
    const bool front = depth == 0;
    if (front) shadow(r, bb::kRadiusPanel, bb::kShadowWindow);
    ra.fillRoundRect(r, radius, c_.bgApp);
    ra.setClip(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.right()),
               static_cast<int>(r.y + band));
    ra.fillRoundRect(r, radius, c_.bgChrome);
    ra.resetClip();
    ra.fillRect({r.x, r.y + band - line, r.w, line}, c_.borderDefault);
    ra.strokeRoundRect(r, radius, line, c_.borderWindow);

    // The title in app-title style; the close box (ZSNES's x+width-10..x+width) as an ✕.
    text(sentenceCase(title), static_cast<float>(x) + 5, static_cast<float>(y) + 5,
         bb::kConsoleAppTitle, front ? c_.textPrimary : c_.textDim, static_cast<float>(width) - 18);
    cross(px(static_cast<float>(x + width) - 4.5f), px(static_cast<float>(y) + 5), dp(3.5f),
          front ? c_.textMuted : c_.textDim);
    return std::make_unique<BlackbirdPainter>(*this, style);
}

void BlackbirdTheme::menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                             WindowButtons buttons) {
    Raster& ra = raster();
    const float line = static_cast<float>(lineWidth());
    const RectF strip = snapped(0, 0, 256, 16);
    ra.fillRect(strip, c_.bgChrome);
    ra.fillRect({strip.x, strip.bottom() - line, strip.w, line}, c_.borderDefault);

    const float radius = dp(bb::kRadiusControl);
    const auto box = [&](int x1, int x2, int y1, int y2) {
        return snapped(static_cast<float>(x1), static_cast<float>(y1),
                       static_cast<float>(x2 + 1 - x1), static_cast<float>(y2 + 1 - y1));
    };
    for (const MenuBarItem& item : kMenuBarItems) {
        const bool on = open == item.id;
        if (on) ra.fillRoundRect(box(item.x1, item.x2, 3, 13), radius, c_.bgControlActive);
        text(sentenceCase(item.label), static_cast<float>(item.x1), 8.5f, bb::kConsoleControl,
             on ? c_.textPrimary : c_.textBody, static_cast<float>(item.x2 + 1 - item.x1),
             Align::Center);
    }
    // The recent-games box: a disclosure chevron.
    if (open == MenuId::Recent) {
        ra.fillRoundRect(box(kRecentBoxX1, kRecentBoxX2, 3, 13), radius, c_.bgControlActive);
    }
    chevron(px(static_cast<float>(kRecentBoxX1 + kRecentBoxX2 + 1) * 0.5f), px(8.5f), dp(3.5f),
            false, open == MenuId::Recent ? c_.textPrimary : c_.textMuted);

    // The window buttons as IconButtons: fullscreen and close, plus minimize under fullscreen
    // in the Windows layout.
    const auto iconButton = [&](const RectF& r, bool pressed) {
        if (pressed) ra.fillRoundRect(r, radius, c_.bgControlActive);
        ra.strokeRoundRect(r, radius, line, c_.borderDefault);
    };
    const auto fullscreen = [&](const RectF& r, bool pressed) {
        iconButton(r, pressed);
        const float s = std::round(dp(7));
        const float w = std::max(1.0f, std::round(dp(1.2f)));
        const RectF icon{std::round(r.x + (r.w - s) * 0.5f), std::round(r.y + (r.h - s) * 0.5f), s,
                         s};
        ra.strokeRoundRect(icon, dp(1), w, pressed ? c_.textPrimary : c_.textMuted);
    };
    const RectF close = box(244, 253, 3, 14);
    if (buttons == WindowButtons::Sdl) {
        fullscreen(box(233, 242, 3, 14), pressedButton == 1);
    } else {
        fullscreen(box(233, 242, 3, 7), pressedButton == 1);
        const RectF minimize = box(233, 242, 9, 13);
        iconButton(minimize, pressedButton == 3);
        const float half = dp(3.5f);
        const float cx = minimize.x + minimize.w * 0.5f;
        const float cy = minimize.y + minimize.h * 0.5f;
        ra.strokeSegment(cx - half, cy, cx + half, cy, std::max(1.0f, dp(1.2f)),
                         pressedButton == 3 ? c_.textPrimary : c_.textMuted);
    }
    iconButton(close, pressedButton == 2);
    cross(close.x + close.w * 0.5f, close.y + close.h * 0.5f, dp(3.5f),
          pressedButton == 2 ? c_.textPrimary : c_.textMuted);

    if (open == MenuId::None) return;

    // ContextMenu: the open drop-down (ZSNES's box is x..x+4+6n by 16..19+10*rows).
    const MenuDef& m = bar.menu(open);
    const int right = m.x + 4 + m.chars * 6;
    const RectF menu = box(m.x, right, 16, 19 + m.rows() * 10);
    const float cardRadius = dp(bb::kRadiusCard);
    shadow(menu, bb::kRadiusCard, bb::kShadowMenu);
    ra.fillRoundRect(menu, cardRadius, over(c_.bgPopover, c_.bgApp));
    ra.strokeRoundRect(menu, cardRadius, line, c_.borderStrong);
    const float itemLeft = static_cast<float>(m.x) + 2;
    const float itemWidth = static_cast<float>(right - m.x) - 3;
    for (int bl = 0; bl < m.rows(); ++bl) {
        const MenuItem& item = m.items[static_cast<std::size_t>(bl)];
        const float top = 17.5f + 10.0f * static_cast<float>(bl);
        const float centerY = 22.5f + 10.0f * static_cast<float>(bl);
        if (item.state == ItemState::Separator) {
            const RectF sep = snapped(itemLeft, centerY, itemWidth, 0);
            const float inset = std::round(dp(6));
            ra.fillRect({sep.x + inset, sep.y, sep.w - 2 * inset, line}, c_.borderMenuSep);
            continue;
        }
        const bool current = bl == row;
        const bool disabled = item.state == ItemState::Disabled;
        if (current) {
            ra.fillRoundRect(snapped(itemLeft, top, itemWidth, 10), radius,
                             disabled ? c_.bgControlActive : a_.accentTint);
        }
        const Argb color = disabled ? c_.stateDisabled : current ? c_.textPrimary : c_.textBody;
        // ZSNES's text starts 2 units into the menu; Blackbird pads its items more.
        const float textX = static_cast<float>(m.textX) + 1.5f;
        const float room = 6.0f * static_cast<float>(m.chars) - 1.5f;
        if (item.verbatim) {
            // "1." and the game's whole name, cut to fit.
            const std::string number = item.text.substr(0, item.text.find('.') + 1);
            const auto drawn = text(number, textX, centerY, bb::kConsoleControl, c_.textDim, room);
            const float gap = (drawn.width + dp(bb::kSpace6)) / unit();
            text(item.data, textX + gap, centerY, bb::kConsoleControl, color, room - gap);
            continue;
        }
        // The label, and a shortcut hint ("[ESC]") in the bb-menu-hint style at the right.
        const auto pieces = piecesOf(item.text, m.chars);
        for (std::size_t k = 0; k < pieces.size(); ++k) {
            const Piece& p = pieces[k];
            if (k == 0) {
                text(sentenceCase(p.text), textX + 6.0f * static_cast<float>(p.start), centerY,
                     bb::kConsoleControl, color, 6.0f * static_cast<float>(p.end - p.start));
            } else {
                const float hintRight = itemLeft + itemWidth - dp(bb::kSpace8) / unit();
                const float hintLeft = textX + 6.0f * static_cast<float>(p.start);
                text(sentenceCase(p.text), hintLeft, centerY, bb::kConsoleMeta,
                     disabled ? c_.stateDisabled : c_.textDim, hintRight - hintLeft, Align::Right);
            }
        }
    }
}

void BlackbirdTheme::bindingPrompt(std::span<const OwnedText> lines, bool large) {
    // Dialog over a scrim, in ZSNES's box (guipresstest/guipresstestb).
    Raster& ra = raster();
    ra.fillRect({0, 0, static_cast<float>(ra.width()), static_cast<float>(ra.height())}, c_.scrim);
    const int x1 = large ? 65 : 75;
    const int y1 = large ? 80 : 95;
    const int x2 = large ? 194 : 180;
    const int y2 = large ? 126 : 131;
    const RectF r = snapped(static_cast<float>(x1), static_cast<float>(y1),
                            static_cast<float>(x2 + 1 - x1), static_cast<float>(y2 + 1 - y1));
    const float radius = dp(bb::kRadiusPanel);
    shadow(r, bb::kRadiusPanel, bb::kShadowModal);
    ra.fillRoundRect(r, radius, c_.bgChrome);
    ra.strokeRoundRect(r, radius, static_cast<float>(lineWidth()), c_.borderStrong);

    // ZSNES breaks one sentence over several lines; a line carries on from the one before it
    // unless that one ended a sentence or was data.
    float centerY = static_cast<float>(y1) + 7.5f;
    bool continues = false;
    for (const OwnedText& line : lines) {
        const std::string shown = line.label ? sentenceCase(line.text, continues) : line.text;
        text(shown, static_cast<float>(x1) + 3, centerY, bb::kConsoleControl,
             line.label ? c_.textBody : c_.textPrimary, static_cast<float>(x2 - x1) - 5,
             Align::Center);
        const char last = line.text.empty() ? '.' : line.text.back();
        continues = line.label && last != '.' && last != '!' && last != '?' && last != ')';
        centerY += 10;
    }
}

void BlackbirdTheme::message(GuiText message) {
    // A toast at the bottom, sized to its text (ZSNES's line is at y 210).
    const std::string shown =
        message.isLabel() ? sentenceCase(message.view()) : std::string(message.view());
    const Font& f = font(bb::kConsoleControl.weight);
    const float sz = size(bb::kConsoleControl);
    const float pad = dp(bb::kSpace12);
    const float maxWidth = px(240);
    const float textWidth = std::min(f.measure(shown, sz), maxWidth - 2 * pad);
    const float w = std::round(textWidth + 2 * pad);
    const float h = std::round(dp(28));
    const RectF r{std::round((px(256) - w) * 0.5f), std::round(px(212.5f) - h * 0.5f), w, h};
    const float radius = dp(bb::kRadiusCard);
    shadow(r, bb::kRadiusCard, bb::kShadowMenu);
    raster().fillRoundRect(r, radius, over(c_.bgToast, c_.bgApp));
    raster().strokeRoundRect(r, radius, static_cast<float>(lineWidth()), c_.borderStrong);
    text(shown, (r.x + pad) / unit(), (r.y + h * 0.5f) / unit(), bb::kConsoleControl, c_.textBody,
         textWidth / unit() + 0.01f, Align::Center);
}

} // namespace retroz::gui
