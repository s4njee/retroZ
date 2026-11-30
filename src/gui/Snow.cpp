// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/Snow.h"

#include "zsnes/ZsnesData.h"

namespace retroz::gui {
namespace {

constexpr std::size_t kFlakes = 200;

// MusicRelVol: ZSNES let the music volume nudge the snow sideways. retroZ has no separate
// music volume, so it uses ZSNES's default of 100%, which adds nothing.
constexpr unsigned kMusicRelVol = 100;

// SantaData: a 16x8 silhouette, drawn in palette index 0.
constexpr std::array<std::uint8_t, 128> kSanta = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, //
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, //
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, //
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, //
    1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 1, 1, //
    1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, //
    1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, //
    1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, //
};

} // namespace

Snow::Snow() : data_(zsnes_data::kSnowData), velDist_(zsnes_data::kSnowVelDist) {}

void Snow::draw(Canvas& canvas) const {
    if (christmas_) {
        // The sleigh is positioned without the 16-pixel margin, so it enters from x = 256.
        long p = static_cast<long>(santaPos_) + 60L * kPitch;
        for (int row = 0; row < 8; ++row, p += kPitch - 16) {
            for (std::size_t col = 0; col < 16; ++col, ++p) {
                if (kSanta[static_cast<std::size_t>(row) * 16 + col] != 0) canvas.set(p, 0);
            }
        }
    }
    for (std::size_t i = 0; i < kFlakes; ++i) {
        const unsigned x = data_[2 * i] >> 8;
        const unsigned y = data_[2 * i + 1] >> 8;
        const std::uint8_t flags = velDist_[2 * i];
        if (flags & 8) {
            canvas.set(static_cast<long>(y) * kPitch + x + kMargin,
                       static_cast<std::uint8_t>(228 + (flags & 3)));
        }
    }
}

void Snow::tick() {
    if (numSnow_ == kFlakes) {
        if (santaNextTicks_ != 0) {
            --santaNextTicks_;
        } else if (--santaPos_ == 0) {
            santaPos_ = 272;
            santaNextTicks_ = 36 * 60;
        }
    } else if (--snowTimer_ == 0) {
        ++numSnow_;
        snowTimer_ = 18;
    }

    const auto volumeNudge = static_cast<std::uint8_t>(100 - kMusicRelVol);
    for (std::size_t i = 0; i < numSnow_; ++i) {
        const auto dx = static_cast<std::uint16_t>(velDist_[2 * i] + 4u * volumeNudge);
        data_[2 * i] = static_cast<std::uint16_t>(data_[2 * i] + dx);
        const auto dy = static_cast<std::uint16_t>(velDist_[2 * i + 1] + 256u);
        data_[2 * i + 1] = static_cast<std::uint16_t>(data_[2 * i + 1] + dy);
        // A flake becomes visible once it wraps back to the top of the screen.
        if (data_[2 * i + 1] <= 0x200) velDist_[2 * i] |= 8;
    }
}

} // namespace retroz::gui
