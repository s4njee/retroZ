// UTF-8 helpers for GUI text. A "character" is what toGuiText (Canvas.h) turns into one byte of
// ZSNES's font: a whole UTF-8 sequence, or one byte of a malformed one. Cutting text by these
// characters and then converting it gives what converting first and cutting bytes gave.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace retroz::gui {

// The length in bytes of the character starting at utf8[i].
std::size_t utf8Step(std::string_view utf8, std::size_t i);

std::size_t utf8Length(std::string_view utf8);

// Up to `count` characters starting at character `start`.
std::string_view utf8Substr(std::string_view utf8, std::size_t start,
                            std::size_t count = std::string_view::npos);

// At most `maxChars` characters: the text, or the text with its longest words (the later of
// equal ones) replaced by "..", so names alike at either end stay apart
// ("WIIMOTE + MOTIONPLUS + CLASSIC .. PRO"). A text that is still too long is cut.
std::string utf8FitWords(std::string_view utf8, std::size_t maxChars);

// Code points; a malformed byte becomes U+FFFD.
std::u32string decodeUtf8(std::string_view utf8);
std::string encodeUtf8(std::u32string_view text);

} // namespace retroz::gui
