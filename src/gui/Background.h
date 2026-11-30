// The paused-game backdrop behind the ZSNES GUI (the conversion at the end of GUISetPal16).
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "gui/Canvas.h"
#include "video/Frame.h"

namespace retroz::gui {

// Fills `canvas` with what ZSNES shows behind its GUI: the last game frame turned into the
// 31-step background ramp (palette 1..31, tinted by the GUI background color). Without a game
// (`game` null or empty) everything is index 1, ZSNES's dark-blue backdrop.
//
// ZSNES summed the 5-bit red, top 5 bits of green and 5-bit blue of each RGB565 pixel, halved
// the sum and looked it up in a 47-entry table. Game line 0 lands on canvas row 1, the first
// visible row. Frames that aren't 256x224 (other systems, hi-res modes) are sampled to
// 256x224 with nearest-neighbour.
void buildBackground(Canvas& canvas, const video::Frame* game);

// The background index for one 0xFFRRGGBB pixel.
std::uint8_t backgroundIndex(std::uint32_t xrgb8888);

} // namespace retroz::gui
