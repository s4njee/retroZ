// The consoles as the library shows them.
#pragma once

#include "library/ui/Icons.h"

#include <span>
#include <string>
#include <string_view>

namespace retroz::library::ui {

struct Console {
    std::string_view key; // as Game::console
    std::string_view name;
    Icon icon;
    int year; // of release, which orders them
    bool handheld;

    std::string_view tierLabel() const;
};

// Arcade, then home consoles and handhelds ordered by release year.
std::span<const Console> consoles();
const Console* console(std::string_view key); // null for one that isn't known
// The files a console's games come in, as text: ".gb and .gbc".
std::string extensionList(std::string_view key);

} // namespace retroz::library::ui
