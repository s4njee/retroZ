// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Background.h"

#include "zsnes/ZsnesData.h"

namespace retroz::gui {

std::uint8_t backgroundIndex(std::uint32_t xrgb8888) {
    const unsigned r5 = (xrgb8888 >> 19) & 0x1Fu;
    const unsigned g5 = (xrgb8888 >> 11) & 0x1Fu;
    const unsigned b5 = (xrgb8888 >> 3) & 0x1Fu;
    return zsnes_data::kGrayTable[(r5 + g5 + b5) >> 1];
}

void buildBackground(Canvas& canvas, const video::Frame* game,
                     std::optional<video::ScaleMode> mode) {
    // Everything outside the game picture (and the whole screen without a game) was black in
    // vidbuffer, which converts to index 1.
    canvas.fill(zsnes_data::kGrayTable[0]);
    if (!game || game->width == 0 || game->height == 0 || game->pixels.empty()) return;

    const auto rect = video::computeViewport(kGuiWidth, kGuiHeight, static_cast<int>(game->width),
                                             static_cast<int>(game->height), 0.0,
                                             mode.value_or(video::ScaleMode::Stretch));
    for (int row = 0; row < rect.height; ++row) {
        const auto sy =
            static_cast<unsigned>(row) * game->height / static_cast<unsigned>(rect.height);
        for (int col = 0; col < rect.width; ++col) {
            const auto sx =
                static_cast<unsigned>(col) * game->width / static_cast<unsigned>(rect.width);
            canvas.set(Canvas::offset(rect.x + col, rect.y + row + kFirstVisibleRow),
                       backgroundIndex(game->at(sx, sy)));
        }
    }
}

} // namespace retroz::gui
