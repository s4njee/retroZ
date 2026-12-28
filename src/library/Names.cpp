#include "library/Names.h"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace retroz::library {
namespace {

// The plain lowercase letter for each of U+00C0 to U+017F; '.' where there is none.
constexpr std::string_view kLatin = "aaaaaa.ceeeeiiii.nooooo..uuuuy.."  // U+00C0
                                    "aaaaaa.ceeeeiiii.nooooo..uuuuy.y"  // U+00E0
                                    "aaaaaaccccccccdd..eeeeeeeeeegggg"  // U+0100
                                    "gggghh..iiiiiiiii...jjkk.lllllll"  // U+0120
                                    "l..nnnnnn...oooooo..rrrrrrssssss"  // U+0140
                                    "sstttt..uuuuuuuuuuuuwwyyyzzzzzz."; // U+0160
static_assert(kLatin.size() == 0x180 - 0xC0);

// Reads one character and moves `i` past it. Returns 0xFFFFFFFF for a byte that isn't UTF-8.
char32_t next(std::string_view text, std::size_t& i) {
    const auto byte = [&](std::size_t at) {
        return at < text.size() ? static_cast<unsigned char>(text[at]) : 0u;
    };
    const unsigned first = byte(i++);
    if (first < 0x80) return first;
    const std::size_t more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1;
    if (first < 0xC2 || first > 0xF4) return 0xFFFFFFFF;
    char32_t c = first & (0x3Fu >> more);
    for (std::size_t n = 0; n < more; ++n) {
        if ((byte(i + n) & 0xC0u) != 0x80u) return 0xFFFFFFFF;
        c = (c << 6u) | (byte(i + n) & 0x3Fu);
    }
    i += more;
    return c;
}

void append(std::string& out, char32_t c) {
    const auto put = [&](char32_t byte) { out += static_cast<char>(byte); };
    if (c < 0x80) {
        put(c);
    } else if (c < 0x800) {
        put(0xC0u | (c >> 6u));
        put(0x80u | (c & 0x3Fu));
    } else if (c < 0x10000) {
        put(0xE0u | (c >> 12u));
        put(0x80u | ((c >> 6u) & 0x3Fu));
        put(0x80u | (c & 0x3Fu));
    } else {
        put(0xF0u | (c >> 18u));
        put(0x80u | ((c >> 12u) & 0x3Fu));
        put(0x80u | ((c >> 6u) & 0x3Fu));
        put(0x80u | (c & 0x3Fu));
    }
}

char32_t lower(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 0x20;
    if (c == '\\') return '/';
    if (c >= 0xC0 && c < 0x180) {
        const char plain = kLatin[c - 0xC0];
        if (plain != '.') return static_cast<unsigned char>(plain);
        if (c < 0xE0 && c != 0xD7 && c != 0xDF) return c + 0x20;
        if (c == 0x152) return 0x153; // OE
        return c;
    }
    if (c >= 0x391 && c <= 0x3A9) return c + 0x20; // Greek
    if (c >= 0x400 && c <= 0x40F) c += 0x50;       // Cyrillic
    if (c >= 0x410 && c <= 0x42F) c += 0x20;
    if (c == 0x439) return 0x438; // й and ё are letters with a mark, too
    if (c == 0x451) return 0x435;
    return c;
}

// The one character that `last` and the mark or letter after it make, or 0.
char32_t joined(char32_t last, char32_t c) {
    const bool kana = (last >= 0x3046 && last <= 0x307B) || (last >= 0x30A6 && last <= 0x30DB);
    if (c == 0x3099 && kana) {
        return last == 0x3046 || last == 0x30A6 ? last + 0x4E : last + 1; // the "u" is apart
    }
    if (c == 0x309A && kana) return last + 2;
    // Hangul syllables are numbered by their letters.
    if (last >= 0x1100 && last < 0x1113 && c >= 0x1161 && c < 0x1176) {
        return 0xAC00 + ((last - 0x1100) * 21 + (c - 0x1161)) * 28;
    }
    if (last >= 0xAC00 && last < 0xD7A4 && (last - 0xAC00) % 28 == 0 && c > 0x11A7 && c < 0x11C3) {
        return last + (c - 0x11A7);
    }
    return 0;
}

} // namespace

std::string matchKey(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    char32_t last = 0;
    std::size_t lastAt = 0;
    for (std::size_t i = 0; i < name.size();) {
        const std::size_t start = i;
        char32_t c = next(name, i);
        if (c == 0xFFFFFFFF) {
            out += name[start];
            last = 0;
            continue;
        }
        if (c >= 0x300 && c < 0x370) continue; // an accent on the character before
        if (const char32_t whole = joined(last, c)) {
            out.resize(lastAt);
            c = whole;
        }
        lastAt = out.size();
        last = lower(c);
        append(out, last);
    }
    return out;
}

} // namespace retroz::library
