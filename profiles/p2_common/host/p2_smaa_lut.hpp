#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace p2_psp::gpu {

// Compact analytic Jimenez-style SMAA Area LUT (160 x 80 RGBA8: R = left/in weight, G = right/out weight).
// Layout: 10 columns x 5 rows of 16x16 sub-tiles, where each sub-tile stores (d_in, d_out) in [0..15]^2
// mapped across edge patterns:
//   row = crossing shape index (0: L-in/R-out, 1: R-in/L-out, 2: symmetric U/both-in, 3: soft diag, 4: reserved)
//   col = quantized span/slope bucket (0..9)
// Pure analytic integration avoids shipping external binary lookup tables while giving smooth bilinear sub-pixel weights.
inline constexpr int kSmaaAreaLutW = 160;
inline constexpr int kSmaaAreaLutH = 80;

inline void generate_smaa_area_lut(std::vector<std::uint32_t> &rgba) {
    rgba.assign(static_cast<std::size_t>(kSmaaAreaLutW) * static_cast<std::size_t>(kSmaaAreaLutH), 0xFF000000u);

    const auto trap_area = [](float d, float span) noexcept -> float {
        if (span <= 0.0f) return 0.0f;
        const float inv = 1.0f / span;
        const float t0 = d * inv;
        const float t1 = (d + 1.0f) * inv;
        if (t0 >= 0.5f) return 0.0f;
        const float u0 = 0.5f - t0;
        const float u1 = std::max(0.0f, 0.5f - t1);
        const float frac = (std::min(t1, 0.5f) - t0) * span;
        return std::clamp(0.5f * (u0 + u1) * frac, 0.0f, 0.5f);
    };

    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 10; ++col) {
            const float slope_scale = 0.85f + 0.035f * static_cast<float>(col);
            for (int ty = 0; ty < 16; ++ty) {
                for (int tx = 0; tx < 16; ++tx) {
                    const float dl = static_cast<float>(tx);
                    const float dr = static_cast<float>(ty);
                    const float span = std::max(1.0f, dl + dr + 1.0f);
                    float wl = 0.0f;
                    float wr = 0.0f;
                    if (row == 0) {
                        // L-in, R-out step crossing.
                        wl = trap_area(dl, span);
                        wr = trap_area(dr, span);
                    } else if (row == 1) {
                        // R-in, L-out step crossing.
                        wl = trap_area(dr, span);
                        wr = trap_area(dl, span);
                    } else if (row == 2) {
                        // Symmetric U-shape (both ends inward): gentler corner preservation.
                        const float m = std::min(dl, dr);
                        wl = trap_area(m, span) * 0.35f;
                        wr = wl;
                    } else if (row == 3) {
                        // Soft diagonal rounding for high-internal-scale (3x/4x/6x) staircases.
                        const float d = std::min(dl, dr);
                        wl = std::clamp(trap_area(d, span * slope_scale) * 1.15f, 0.0f, 0.5f);
                        wr = wl;
                    }
                    const auto r8 = static_cast<std::uint32_t>(std::clamp(std::lround(wl * 2.0f * 255.0f), 0l, 255l));
                    const auto g8 = static_cast<std::uint32_t>(std::clamp(std::lround(wr * 2.0f * 255.0f), 0l, 255l));
                    const int px = col * 16 + tx;
                    const int py = row * 16 + ty;
                    rgba[static_cast<std::size_t>(py) * static_cast<std::size_t>(kSmaaAreaLutW) +
                         static_cast<std::size_t>(px)] = 0xFF000000u | r8 | (g8 << 8u);
                }
            }
        }
    }
}

} // namespace p2_psp::gpu
