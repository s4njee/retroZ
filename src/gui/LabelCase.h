// How themes re-case the GUI's labels (docs/themes-plan.md, decision 6). ZSNES writes every
// label in capitals; the other themes show them in sentence case, keeping acronyms such as
// ROM, GUI and BIOS in capitals. Data (file names, values, anything typed) is never re-cased.
#pragma once

#include <string>
#include <string_view>

namespace retroz::gui {

// "SAVE STATE" -> "Save state", "GUI OPTS" -> "GUI opts", "SWAP L/R MBUTTONS" ->
// "Swap L/R mbuttons". A word stays in capitals when it's on the acronym list, is a single
// letter (a button or a channel: A, B, L, R, G) or holds a digit (N64, PS1, 2XSAI). The first
// letter, and the first after a full stop, is a capital unless `continues` says the text
// carries on a sentence from an earlier line. Only ASCII letters change, so a shortcut letter
// keeps its index.
std::string sentenceCase(std::string_view label, bool continues = false);

// Whether `word` (in capitals) stays in capitals.
bool isAcronym(std::string_view word);

} // namespace retroz::gui
