#include "library/ui/Icons.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <string>
#include <utility>

namespace retroz::library::ui {
namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(Icon::Count)> kPaths = {
    "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z",
    "M12 3.5l2.6 5.4 5.9 .8-4.3 4.1 1.1 5.9-5.3-2.9-5.3 2.9 1.1-5.9-4.3-4.1 5.9-.8z",
    "M3 12a9 9 0 1 0 3-6.7L3 8M3 3v5h5M12 7v5l3.5 2",
    "M10 5H3M12 19H3M14 3v4M16 17v4M21 12h-9M21 19h-5M21 5h-7M8 10v4M8 12H3",
    "M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01",
    "M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2zM10 8.5l5 3.5-5 3.5z",
    "M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7ZM14 2v4a2 2 0 0 0 2 2h4M8 13h8M8 "
    "17h5",
    "M11 3a8 8 0 0 1 0 16a8 8 0 0 1 0-16M21 21l-4.3-4.3",
    "M18 6L6 18M6 6l12 12",
    "M6 9l6 6 6-6",
    "M20 6L9 17l-5-5",
    "M17.5 19H9a7 7 0 1 1 6.71-9h1.79a4.5 4.5 0 1 1 0 9Z",
    "M3 7h18v10H3zM3 12h18M7 14.6h2M15 14.6h2",
    "M7 7.5h10a4.5 4.5 0 0 1 0 9c-2 0-2.5-1.5-4-1.5h-2c-1.5 0-2 1.5-4 1.5a4.5 4.5 0 0 1 0-9zM7 "
    "10.5v3M5.5 12h3M16 12.8h.01M18.2 11.2h.01",
    "M4 6h16a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1zM12 8.5a3.5 3.5 0 1 1 "
    "0 7a3.5 3.5 0 0 1 0-7zM6 15h.01M18 15h.01",
    "M12 5c5 0 8 1.3 8 4v6a1.8 1.8 0 0 1-3.6 0v-2.5H13.8V18a1.8 1.8 0 0 1-3.6 0v-5.5H7.6V15A1.8 "
    "1.8 0 0 1 4 15V9c0-2.7 3-4 8-4z",
    "M4 9h16v11H4zM8 9V5h8v4M12 11.5a3 3 0 1 1 0 6a3 3 0 0 1 0-6z",
    "M9 3h6a1 1 0 0 1 1 1v16a1 1 0 0 1-1 1H9a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1zM11.5 7v6M11.5 17h.01",
    "M5 6h14a3 3 0 0 1 3 3v6a3 3 0 0 1-3 3H5a3 3 0 0 1-3-3V9a3 3 0 0 1 3-3zM7.5 9h9v6h-9zM4.7 "
    "10.5h.01M19.3 10.5h.01",
    "M5 6h14a3 3 0 0 1 3 3v6a3 3 0 0 1-3 3H5a3 3 0 0 1-3-3V9a3 3 0 0 1 3-3zM7 6v12M17 6v12",
    "M7 2h10a1 1 0 0 1 1 1v18a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V3a1 1 0 0 1 1-1zM9.5 6h5v5h-5zM9.5 "
    "15.5h.01M14.5 15.5h.01",
    "M7 2h10a1 1 0 0 1 1 1v15a4 4 0 0 1-4 4H7a1 1 0 0 1-1-1V3a1 1 0 0 1 1-1zM9.5 6h5v5h-5zM9.5 "
    "14.5v3M8 16h3M15 16h.01",
    "M5 7h14a3 3 0 0 1 3 3v3a4 4 0 0 1-4 4H6a4 4 0 0 1-4-4v-3a3 3 0 0 1 3-3zM9 10.5h6v3H9z",
    "M5 2.5h14v8H5zM5 13.5h14v8H5zM9 17.5h6",
    "M7 7h10a5 5 0 0 1 0 10H7A5 5 0 0 1 7 7zM8.5 10h7v4h-7z",
    // Genesis: its pad, with three buttons in a row
    "M7 7h10a5 5 0 0 1 5 5c0 3-1.5 5-3.5 5c-2 0-2.5-2-4-2h-5c-1.5 0-2 2-4 2c-2 0-3.5-2-3.5-5a5 5 0 "
    "0 1 5-5zM7 10v3M5.5 11.5h3M13.5 12h.01M16 11.4h.01M18.5 10.8h.01",
    // Master System: the console with its card slot
    "M3 8h18v9H3zM3 13h7M14 11h4M14 17v-6",
    // Game Gear: wide, with its screen in the middle
    "M6 5h12a4 4 0 0 1 4 4v6a4 4 0 0 1-4 4H6a4 4 0 0 1-4-4V9a4 4 0 0 1 4-4zM8.5 "
    "9h7v6h-7zM5.3 12h.01M18.7 12h.01",
    // Sega CD: a disc
    "M12 3a9 9 0 0 1 0 18a9 9 0 0 1 0-18M12 9.5a2.5 2.5 0 0 1 0 5a2.5 2.5 0 0 1 0-5",
    // 32X: the unit that sits in the cartridge slot
    "M8 4h8v5H8zM4 9h16v5a3 3 0 0 1-3 3H7a3 3 0 0 1-3-3zM9 17v3h6v-3",
    // PC Engine: a HuCard and the console slot
    "M5 12H3v7h18v-7h-2M7 15h10M8 4h8v8H8zM10.5 7h3",
    // PC Engine CD: a disc with the drive below it
    "M5 15l-2 3v3h18v-3l-2-3M12 3a6 6 0 0 1 0 12a6 6 0 0 1 0-12M12 8v2M16 18h2",
    // Neo Geo Pocket: thumbstick and two buttons flanking the display
    "M5 4h14l2 2v12l-2 2H5l-2-2V6zM8 7h8v6H8zM7 16h.01M15 16h.01M18 15h.01",
    // WonderSwan: two direction pads on the left, opposite the display and face buttons
    "M4 6h16a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2z"
    "M8 9h8v6H8zM5 10v.01M5 14v.01M19 10v.01M19 14v.01",
    // Virtual Boy: visor and stand
    "M4 5h16l2 3v6l-3 2h-3l-2-3h-4l-2 3H5l-3-2V8zM10 16l-2 5m6-5 2 5M7 9h.01M17 9h.01",
    // Atari 2600: joystick and fire button
    "M4 13h16l2 3v3H2v-3zM12 13V7M12 4a1.5 1.5 0 0 1 0 3a1.5 1.5 0 0 1 0-3M17 16h.01",
    // Atari 7800: angular console and cartridge slot
    "M5 8h14l3 6v4H2v-4zM2 14h20M9 11h6M5 16.5h.01",
    // Lynx: screen, direction pad, and curved grip
    "M5 5h14l3 3v8l-3 3H5l-3-3V8zM8 8h8v8H8zM5 11v2m-1-1h2M19 11h.01M20 14h.01",
    // Saturn: top-loading console with two controller ports
    "M5 5h14l3 7v7H2v-7zM2 14h20M6 16.5h3M15 16.5h3M12 7a5 2.5 0 0 1 0 5a5 2.5 0 0 1 0-5",
    // Dreamcast: square lid and four front controller ports
    "M5 4h14l2 7v8H3v-8zM3 14h18M7 16.5h.01M10.3 16.5h.01M13.7 16.5h.01M17 16.5h.01"
    "M12 6a4 3 0 0 1 0 6a4 3 0 0 1 0-6",
    // Arcade: cabinet, control panel, and coin door
    "M6 3h12l-2 8 4 4v6H4v-6l4-4zM9 6h6l-1 5h-4zM4 15h16M9 13h.01M15 13h.01M11 18h2",
    // PlayStation 2: vertical console with a disc slot and vents.
    "M7 2h10v20H7zM10 3v18M13 6h2M13 9h2M13 15h2M13 18h2",
    // Nintendo 3DS: two displays with a wider top screen and a circle pad.
    "M3 3h18v8H3zM6 5.5h12M3 13h18v8H3zM9 15h6v4H9zM6 16h.01M18 17h.01",
    "M5 3h14v14h-2v4H7v-4H5zM9 7h6v5H9z",
};

struct Point {
    float x = 0, y = 0;
};
Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point operator*(Point a, float k) { return {a.x * k, a.y * k}; }
Point mid(Point a, Point b) { return (a + b) * 0.5f; }

class PathReader {
public:
    explicit PathReader(std::string_view path) : text_(path) {}

    std::vector<Segment> read() {
        char command = 0;
        while (skip(), at_ < text_.size()) {
            const char c = text_[at_];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                command = c;
                ++at_;
            } else if (command == 0) {
                break;
            }
            if (!step(command)) break;
            if (command == 'M') command = 'L';
            if (command == 'm') command = 'l';
        }
        return std::move(out_);
    }

private:
    void skip() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == ',')) ++at_;
    }
    float number() {
        skip();
        // Not std::from_chars: Apple's library has no floating-point version of it.
        const bool minus = at_ < text_.size() && text_[at_] == '-';
        if (minus) ++at_;
        float value = 0, place = 0;
        const std::size_t start = at_;
        for (; at_ < text_.size(); ++at_) {
            const char c = text_[at_];
            if (c == '.' && place == 0) {
                place = 1;
            } else if (c >= '0' && c <= '9') {
                if (place != 0) place *= 10;
                value = value * 10 + static_cast<float>(c - '0');
            } else {
                break;
            }
        }
        if (at_ == start) bad_ = true;
        if (place > 1) value /= place;
        return minus ? -value : value;
    }
    Point point(bool relative) {
        const float x = number();
        const float y = number();
        return relative ? now_ + Point{x, y} : Point{x, y};
    }
    void line(Point to) {
        out_.push_back({now_.x, now_.y, to.x, to.y});
        now_ = to;
    }

    bool step(char command) {
        const bool relative = command >= 'a';
        switch (command) {
        case 'M':
        case 'm': now_ = start_ = point(relative); break;
        case 'L':
        case 'l': line(point(relative)); break;
        case 'H':
        case 'h': {
            const float x = number();
            line({relative ? now_.x + x : x, now_.y});
            break;
        }
        case 'V':
        case 'v': {
            const float y = number();
            line({now_.x, relative ? now_.y + y : y});
            break;
        }
        case 'C':
        case 'c': {
            const Point a = point(relative), b = point(relative), to = point(relative);
            const Point from = now_;
            constexpr int kSteps = 12;
            for (int i = 1; i <= kSteps; ++i) {
                const float t = static_cast<float>(i) / kSteps;
                const Point ab = from + (a - from) * t, bc = a + (b - a) * t, cd = b + (to - b) * t;
                const Point abc = ab + (bc - ab) * t, bcd = bc + (cd - bc) * t;
                line(abc + (bcd - abc) * t);
            }
            break;
        }
        case 'A':
        case 'a': {
            const float radius = number();
            number(); // the other radius: the icons only have circles
            number(); // and its rotation
            const bool large = number() != 0;
            const bool clockwise = number() != 0;
            arc(point(relative), radius, large, clockwise);
            break;
        }
        case 'Z':
        case 'z': line(start_); break;
        default: return false;
        }
        return !bad_;
    }

    void arc(Point to, float radius, bool large, bool clockwise) {
        const Point half = (to - now_) * 0.5f;
        const float halfSq = half.x * half.x + half.y * half.y;
        if (halfSq == 0) return;
        const float away = std::sqrt(std::max(radius * radius - halfSq, 0.0f) / halfSq);
        const float side = large == clockwise ? -away : away;
        const Point centre = mid(now_, to) + Point{-half.y * side, half.x * side};
        const Point from = now_;
        // Half way along the arc: across the centre from the chord's middle, or beside it.
        Point top = away > 0.001f ? (mid(from, to) - centre) * (large ? -1.0f : 1.0f)
                                  : Point{half.y, -half.x} * (clockwise ? 1.0f : -1.0f);
        const float length = std::sqrt(top.x * top.x + top.y * top.y);
        const float reach = std::sqrt((from.x - centre.x) * (from.x - centre.x) +
                                      (from.y - centre.y) * (from.y - centre.y));
        top = centre + top * (reach / length);
        split(from, top, centre, reach, 3);
        split(top, to, centre, reach, 3);
    }
    void split(Point from, Point to, Point centre, float radius, int depth) {
        if (depth == 0) {
            line(to);
            return;
        }
        const Point m = mid(from, to) - centre;
        const float length = std::sqrt(m.x * m.x + m.y * m.y);
        const Point top = length > 0 ? centre + m * (radius / length) : to;
        split(from, top, centre, radius, depth - 1);
        split(top, to, centre, radius, depth - 1);
    }

    std::string_view text_;
    std::size_t at_ = 0;
    bool bad_ = false;
    Point now_, start_;
    std::vector<Segment> out_;
};

float distanceSq(const Segment& s, float x, float y) {
    const float dx = s.bx - s.ax, dy = s.by - s.ay;
    const float lengthSq = dx * dx + dy * dy;
    float t = lengthSq > 0 ? ((x - s.ax) * dx + (y - s.ay) * dy) / lengthSq : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float ox = x - (s.ax + t * dx), oy = y - (s.ay + t * dy);
    return ox * ox + oy * oy;
}

} // namespace

std::vector<Segment> pathSegments(std::string_view path) { return PathReader(path).read(); }

const std::vector<std::uint8_t>& iconMask(Icon icon, int side) {
    static std::map<std::pair<Icon, int>, std::vector<std::uint8_t>> masks;
    const auto [it, isNew] = masks.try_emplace({icon, side});
    auto& mask = it->second;
    if (!isNew || side <= 0) return mask;
    mask.resize(static_cast<std::size_t>(side) * static_cast<std::size_t>(side));
    const auto segments = pathSegments(kPaths[static_cast<std::size_t>(icon)]);
    const float scale = static_cast<float>(side) / 24.0f;
    std::size_t at = 0;
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x, ++at) {
            const float px = (static_cast<float>(x) + 0.5f) / scale;
            const float py = (static_cast<float>(y) + 0.5f) / scale;
            float nearest = 1000;
            for (const auto& s : segments) nearest = std::min(nearest, distanceSq(s, px, py));
            const float edge = (std::sqrt(nearest) - 1.0f) * scale; // 1 = half the stroke
            mask[at] = static_cast<std::uint8_t>(
                std::lround(std::clamp(0.5f - edge, 0.0f, 1.0f) * 255.0f));
        }
    }
    return mask;
}

} // namespace retroz::library::ui
