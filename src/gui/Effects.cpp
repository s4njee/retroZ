// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md). Fire by Frank Jan Sorensen, Joachim Fenkes, Stefan Goehler,
// Jonas Quinn et al.; smoke by Stainless et al.; water by Pharos, Nach et al.
#include "gui/Effects.h"

#include "zsnes/ZsnesData.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace retroz::gui {
namespace {

std::size_t at(int i) { return static_cast<std::size_t>(i); }
constexpr long kBottomRow = 223L * 288; // the first byte of the last buffer row
int fsin(int x) { return zsnes_data::kFSin[at(x & 2047)]; }
int fcos(int x) { return zsnes_data::kFCos[at(x & 2047)]; }

} // namespace

void Effects::draw(Canvas& canvas, config::GuiEffect effect) {
    switch (effect) {
    case config::GuiEffect::WaterA: drawWater(canvas, true); break;
    case config::GuiEffect::WaterB: drawWater(canvas, false); break;
    case config::GuiEffect::Burn: drawBurn(canvas); break;
    case config::GuiEffect::Smoke: drawSmoke(canvas); break;
    case config::GuiEffect::None:
    case config::GuiEffect::Snow: break; // snow is gui/Snow
    }
}

// --- burn.c -----------------------------------------------------------------------------------

void Effects::drawBurn(Canvas& canvas) {
    constexpr int kRootRand = 20, kDecay = 5, kMinY = 1, kSmooth = 1, kMinFire = 50;
    constexpr int kXStart = 0, kXEnd = 287, kFireIncrease = 3;
    const auto randint = [this](int a) { return rand() % a; };

    if (!burnStarted_) {
        burnStarted_ = true;
        flames_.fill(0);
        moreFire_ = 1;
        burn_.assign(at(kW * kH), 0);
    }

    // Put the values from the flame array on the bottom line.
    std::copy(flames_.begin(), flames_.end(), burn_.begin() + kBottomRow + kXStart);

    // The flames.
    for (int i = kXStart; i <= kXEnd; ++i) {
        for (int j = kMinY; j <= kH - 1; ++j) {
            const int v = burn_[at(j * kW + i)];
            // ZSNES tested v == 0 as well, which v < decay already covers.
            if (v < kDecay || i <= kXStart || i >= kXEnd) {
                burn_[at((j - 1) * kW + i)] = 0;
            } else {
                const int dx = randint(3) - 1;
                burn_[at((j - 1) * kW + (i - dx))] = static_cast<std::uint8_t>(v - randint(kDecay));
            }
        }
    }

    // A match.
    if (randint(150) == 0) {
        const int start = kXStart + randint(kXEnd - kXStart - 5);
        std::fill_n(flames_.begin() + start, 5, std::uint8_t{255});
    }

    // The root of the flames.
    for (int i = kXStart; i <= kXEnd; ++i) {
        int x = flames_[at(i)];
        if (x < kMinFire) {
            if (x > 10) x += randint(kFireIncrease);
        } else {
            x += (randint(kRootRand * 2 + 1) - kRootRand) + moreFire_;
        }
        if (x > 255) x = 255;
        flames_[at(i)] = static_cast<std::uint8_t>(x);
    }

    // Smooth the root so the flames aren't discrete.
    for (int i = kXStart + kSmooth; i <= kXEnd - kSmooth; ++i) {
        int x = 0;
        for (int j = -kSmooth; j <= kSmooth; ++j) x += flames_[at(i + j)];
        flames_[at(i)] = static_cast<std::uint8_t>(x / ((kSmooth << 1) + 1));
    }

    for (int x = 0; x < kW * kH; ++x) {
        const int i = canvas.get(x);
        const int j = burn_[at(x)] >> 3;
        canvas.set(x, static_cast<std::uint8_t>(j > i ? j : ((i + j) >> 1) + 1));
    }
}

// --- smoke.c ----------------------------------------------------------------------------------

void Effects::smokeBottomLine() {
    smokeLine_.fill(0);
    for (int& spot : hotspots_) {
        for (int c = spot - 20; c < spot + 20; ++c) {
            if (c >= 0 && c < kW) {
                // Stored in an unsigned char, so 256 wraps to 0 as in ZSNES.
                smokeLine_[at(c)] = static_cast<std::uint8_t>(
                    std::min(smokeLine_[at(c)] + 20 - std::abs(spot - c), 256));
            }
        }
        spot += (rand() & 7) - 3;
        if (spot < 0) {
            spot += kW;
        } else if (spot >= kW) {
            spot -= kW;
        }
    }
    std::copy(smokeLine_.begin(), smokeLine_.end(), smoke_.begin() + kBottomRow);
}

void Effects::drawSmoke(Canvas& canvas) {
    const auto rise = [this] {
        for (int y = 0; y < kH - 1; ++y) {
            for (int x = 0; x < kW; ++x) {
                int pixel = smoke_[at((y + 1) * kW + x)];
                if (pixel > 0) --pixel;
                smoke_[at(y * kW + x)] = static_cast<std::uint8_t>(pixel);
            }
        }
    };
    if (!smokeStarted_) {
        smoke_.assign(at(kW * kH), 0);
        for (int& spot : hotspots_) spot = rand() % kW;
        for (int i = 0; i < kH; ++i) {
            smokeBottomLine();
            rise();
        }
        smokeStarted_ = true;
    }
    smokeBottomLine();
    rise();

    for (int i = 0; i < kW * kH; ++i) {
        const int pixel = canvas.get(i);
        const int pixel2 = smoke_[at(i)] / 8;
        canvas.set(i,
                   static_cast<std::uint8_t>(pixel2 > pixel ? pixel2 : (pixel + pixel2) / 2 + 1));
    }
}

// --- water.c ----------------------------------------------------------------------------------

void Effects::sineBlob(int x, int y, int radius, int height, int page) {
    const float length =
        (1024.0f / static_cast<float>(radius)) * (1024.0f / static_cast<float>(radius));
    if (x < 0) x = 1 + radius + rand() % (kW - 2 * radius - 1);
    if (y < 0) y = 1 + radius + rand() % (kH - 2 * radius - 1);
    const int radSquare = radius * radius;
    height /= 8;

    int left = -radius, right = radius, top = -radius, bottom = radius;
    if (x - radius < 1) left -= (x - radius - 1);
    if (y - radius < 1) top -= (y - radius - 1);
    if (x + radius > kW - 1) right -= (x + radius - kW + 1);
    if (y + radius > kH - 1) bottom -= (y + radius - kH + 1);

    auto& h = height_[at(page)];
    for (int cy = top; cy < bottom; ++cy) {
        for (int cx = left; cx < right; ++cx) {
            const int square = cy * cy + cx * cx;
            if (square < radSquare) {
                const auto dist = static_cast<int>(std::sqrt(static_cast<float>(square) * length));
                h[at(kW * (cy + y) + cx + x)] += ((fcos(dist) + 0xffff) * height) >> 19;
            }
        }
    }
}

void Effects::drawWater(Canvas& canvas, bool waterA) {
    constexpr int kDensity = 5, kPHeight = 400, kRadius = 30, kLight = 1;
    for (auto& h : height_) {
        if (h.empty()) h.assign(at(kW * kH), 0);
    }
    waterScreen_.resize(at(kW * kH)); // static in ZSNES: zero at start, borders stay zero

    // DrawWaterWithLight.
    {
        const auto& ptr = height_[at(page_)];
        const auto sample = [&](int offset) {
            const int dx = ptr[at(offset)] - ptr[at(offset + 1)];
            const int dy = ptr[at(offset)] - ptr[at(offset + kW)];
            int p = offset + kW * (dy >> 3) + (dx >> 3);
            if (p > kH * kW) p = (p % kW) + ((kH - ((p - (kH * kW)) / kW)) * kW);
            if (p < 0) p = (kW + (p % kW)) + std::abs(p / kW) * kW;
            int c = canvas.get(p);
            c -= dx >> kLight;
            c = std::clamp(c, 1, 31);
            waterScreen_[at(offset)] = static_cast<std::uint8_t>(c);
        };
        int offset = kW + 1;
        for (const int y = (kH - 1) * kW; offset < y; offset += 2) {
            for (const int x = offset + kW - 2; offset < x; ++offset) {
                sample(offset);
                ++offset;
                sample(offset);
            }
        }
        for (int i = 0; i < kW * kH; ++i) canvas.set(i, waterScreen_[at(i)]);
    }

    const int mode = waterA ? 0x0001 : 0x0004;
    if (mode & 1) { // the surfer
        const int x =
            kW / 2 + ((((fsin((xang_ * 65) >> 8) >> 8) * (fsin((xang_ * 349) >> 8) >> 8)) *
                       ((kW - 8) / 2)) >>
                      16);
        const int y =
            kH / 2 + ((((fsin((yang_ * 377) >> 8) >> 8) * (fsin((yang_ * 84) >> 8) >> 8)) *
                       ((kH - 8) / 2)) >>
                      16);
        xang_ += 13;
        yang_ += 12;
        sineBlob((ox_ + x) / 2, (oy_ + y) / 2, 3, -1200, page_);
        sineBlob(x, y, 4, -2000, page_);
        ox_ = x;
        oy_ = y;
    }
    if (mode & 4) {
        if (rand() % 14 == 7) {
            const int x = rand() % (kW - 2) + 1;
            const int y = rand() % (kH - 2) + 1;
            sineBlob(x, y, kRadius, -kPHeight * 6, page_);
        }
    }

    // CalcWater.
    {
        auto& nptr = height_[at(page_ ^ 1)];
        const auto& optr = height_[at(page_)];
        int count = kW + 1;
        for (const int y = (kH - 1) * kW; count < y; count += 2) {
            for (const int x = count + kW - 2; count < x; ++count) {
                const int newh =
                    ((optr[at(count + kW)] + optr[at(count - kW)] + optr[at(count + 1)] +
                      optr[at(count - 1)] + optr[at(count - kW - 1)] + optr[at(count - kW + 1)] +
                      optr[at(count + kW - 1)] + optr[at(count + kW + 1)]) >>
                     2) -
                    nptr[at(count)];
                nptr[at(count)] = newh - (newh >> kDensity);
            }
        }
    }
    page_ ^= 1;
}

} // namespace retroz::gui
