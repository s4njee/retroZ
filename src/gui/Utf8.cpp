#include "gui/Utf8.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace retroz::gui {
namespace {

// Decodes the character at utf8[i]: its code point (U+FFFD when malformed) and length.
std::pair<char32_t, std::size_t> decodeAt(std::string_view utf8, std::size_t i) {
    const auto lead = static_cast<unsigned char>(utf8[i]);
    if (lead < 0x80) return {lead, 1};
    std::size_t length = 0;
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
        return {U'�', 1}; // a stray continuation byte
    }
    if (i + length > utf8.size()) return {U'�', 1};
    for (std::size_t k = 1; k < length; ++k) {
        const auto cont = static_cast<unsigned char>(utf8[i + k]);
        if ((cont & 0xC0) != 0x80) return {U'�', 1};
        cp = (cp << 6u) | (cont & 0x3Fu);
    }
    return {cp, length};
}

} // namespace

std::size_t utf8Step(std::string_view utf8, std::size_t i) { return decodeAt(utf8, i).second; }

std::size_t utf8Length(std::string_view utf8) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < utf8.size(); i += utf8Step(utf8, i)) ++n;
    return n;
}

std::string_view utf8Substr(std::string_view utf8, std::size_t start, std::size_t count) {
    std::size_t i = 0;
    for (std::size_t n = 0; n < start && i < utf8.size(); ++n) i += utf8Step(utf8, i);
    std::size_t end = i;
    for (std::size_t n = 0; n < count && end < utf8.size(); ++n) end += utf8Step(utf8, end);
    return utf8.substr(i, end - i);
}

std::string utf8FitWords(std::string_view utf8, std::size_t maxChars) {
    std::vector<std::string> words;
    for (std::size_t start = 0; start <= utf8.size();) {
        const std::size_t space = std::min(utf8.find(' ', start), utf8.size());
        words.emplace_back(utf8.substr(start, space - start));
        start = space + 1;
    }
    const auto joined = [&] {
        std::string text;
        for (const std::string& w : words) {
            if (!text.empty()) text += ' ';
            text += w;
        }
        return text;
    };
    std::string text = joined();
    while (utf8Length(text) > maxChars) {
        std::size_t longest = words.size();
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (words[i] == "..") continue;
            if (longest == words.size() || utf8Length(words[i]) >= utf8Length(words[longest])) {
                longest = i;
            }
        }
        // Keep at least one word whole; a lone long word is cut below instead.
        const auto whole =
            std::ranges::count_if(words, [](const std::string& w) { return w != ".."; });
        if (longest == words.size() || utf8Length(words[longest]) <= 2 || whole <= 1) break;
        words[longest] = "..";
        // Two cut words side by side read as one.
        if (longest + 1 < words.size() && words[longest + 1] == "..") {
            words.erase(words.begin() + static_cast<std::ptrdiff_t>(longest) + 1);
        }
        if (longest > 0 && words[longest - 1] == "..") {
            words.erase(words.begin() + static_cast<std::ptrdiff_t>(longest));
        }
        text = joined();
    }
    if (utf8Length(text) > maxChars) text = std::string(utf8Substr(text, 0, maxChars));
    return text;
}

std::u32string decodeUtf8(std::string_view utf8) {
    std::u32string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        const auto [cp, length] = decodeAt(utf8, i);
        out.push_back(cp);
        i += length;
    }
    return out;
}

std::string encodeUtf8(std::u32string_view text) {
    std::string out;
    for (char32_t c : text) {
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6u)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3Fu)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12u)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3Fu)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18u)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6u) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3Fu)));
        }
    }
    return out;
}

} // namespace retroz::gui
