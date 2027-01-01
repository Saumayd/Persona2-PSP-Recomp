#include "p2_postprocess.hpp"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>

namespace p2_psp {
namespace {

constexpr int kBlockSize = 16;
constexpr int kSearchRadius = 8;

[[nodiscard]] inline int px_sad(std::uint32_t a, std::uint32_t b) noexcept {
    const int dr = std::abs(static_cast<int>(a & 0xFFu) - static_cast<int>(b & 0xFFu));
    const int dg = std::abs(static_cast<int>((a >> 8u) & 0xFFu) - static_cast<int>((b >> 8u) & 0xFFu));
    const int db = std::abs(static_cast<int>((a >> 16u) & 0xFFu) - static_cast<int>((b >> 16u) & 0xFFu));
    return dr + dg + db;
}

[[nodiscard]] inline std::uint32_t sample_bilinear_clamped(
    const std::uint32_t *img, int w, int h, float fx, float fy) noexcept {
    const float cx = std::clamp(fx, 0.0f, static_cast<float>(w - 1));
    const float cy = std::clamp(fy, 0.0f, static_cast<float>(h - 1));
    const int x0 = static_cast<int>(cx);
    const int y0 = static_cast<int>(cy);
    const int x1 = std::min(x0 + 1, w - 1);
    const int y1 = std::min(y0 + 1, h - 1);
    const int tx = static_cast<int>((cx - static_cast<float>(x0)) * 256.0f);
    const int ty = static_cast<int>((cy - static_cast<float>(y0)) * 256.0f);

    const std::uint32_t p00 = img[y0 * w + x0];
    const std::uint32_t p10 = img[y0 * w + x1];
    const std::uint32_t p01 = img[y1 * w + x0];
    const std::uint32_t p11 = img[y1 * w + x1];

    const auto interp_ch = [&](int shift) -> std::uint32_t {
        const int c00 = static_cast<int>((p00 >> shift) & 0xFFu);
        const int c10 = static_cast<int>((p10 >> shift) & 0xFFu);
        const int c01 = static_cast<int>((p01 >> shift) & 0xFFu);
        const int c11 = static_cast<int>((p11 >> shift) & 0xFFu);
        const int top = c00 + (((c10 - c00) * tx) >> 8);
        const int bot = c01 + (((c11 - c01) * tx) >> 8);
        return static_cast<std::uint32_t>(std::clamp(top + (((bot - top) * ty) >> 8), 0, 255));
    };
    return interp_ch(0) | (interp_ch(8) << 8u) | (interp_ch(16) << 16u) | 0xFF000000u;
}

[[nodiscard]] inline std::uint32_t lerp_rgba(std::uint32_t a, std::uint32_t b, int w_b_256) noexcept {
    const int w_a = 256 - w_b_256;
    const std::uint32_t r = ((a & 0xFFu) * w_a + (b & 0xFFu) * w_b_256) >> 8u;
    const std::uint32_t g = (((a >> 8u) & 0xFFu) * w_a + ((b >> 8u) & 0xFFu) * w_b_256) >> 8u;
    const std::uint32_t bl = (((a >> 16u) & 0xFFu) * w_a + ((b >> 16u) & 0xFFu) * w_b_256) >> 8u;
    return r | (g << 8u) | (bl << 16u) | 0xFF000000u;
}

[[nodiscard]] inline int block_sad(
    const std::uint32_t *prev, const std::uint32_t *curr, int w, int h, int bx, int by, int dx, int dy) noexcept {
    int sad = 0;
    for (int y = 0; y < kBlockSize; y += 2) {
        const int cy = by + y;
        const int py = std::clamp(cy - dy, 0, h - 1);
        for (int x = 0; x < kBlockSize; x += 2) {
            const int cx = bx + x;
            const int px = std::clamp(cx - dx, 0, w - 1);
            sad += px_sad(curr[cy * w + cx], prev[py * w + px]);
        }
    }
    return sad;
}

[[nodiscard]] inline float px_luma_f(std::uint32_t abgr) noexcept {
    const float r = static_cast<float>(abgr & 0xFFu);
    const float g = static_cast<float>((abgr >> 8u) & 0xFFu);
    const float b = static_cast<float>((abgr >> 16u) & 0xFFu);
    return (0.299f * r + 0.587f * g + 0.114f * b) * (1.0f / 255.0f);
}

inline void easu_set(
    float &dir_x, float &dir_y, float &len, float w,
    float la, float lb, float lc, float ld, float le) noexcept {
    // Accumulates weighted edge gradient and coherence length for one corner of the 2x2 center quad.
    const float dc = ld - lc;
    const float cb = lc - lb;
    const float max_x = std::max(std::abs(dc), std::abs(cb));
    const float dx = ld - lb;
    const float lx = max_x > 1e-5f ? std::clamp(std::abs(dx) / max_x, 0.0f, 1.0f) : 0.0f;
    dir_x += dx * w;

    const float ec = le - lc;
    const float ca = lc - la;
    const float max_y = std::max(std::abs(ec), std::abs(ca));
    const float dy = le - la;
    const float ly = max_y > 1e-5f ? std::clamp(std::abs(dy) / max_y, 0.0f, 1.0f) : 0.0f;
    dir_y += dy * w;

    const float l_sum = (lx * lx + ly * ly) * 0.5f;
    len += l_sum * w;
}

inline void easu_tap(
    float &ar, float &ag, float &ab, float &aw, float fx, float fy, float dir_x, float dir_y,
    float len_across, float len_along, float lob, float clp, const std::uint32_t px) noexcept {
    // Rotate sample offset into gradient frame: rx is perpendicular to the edge, ry runs along it.
    const float rx = fx * dir_x + fy * dir_y;
    const float ry = fx * (-dir_y) + fy * dir_x;
    const float sx = rx * len_across;
    const float sy = ry * len_along;
    const float d2 = std::min(sx * sx + sy * sy, clp);
    // AMD FSR 1.0 Lanczos2 polynomial approximation: crosses 0 at d2=1 and d2=1/lob (lob in [0.25, 0.5]).
    const float w_b = 0.4f * d2 - 1.0f;
    const float w_a = lob * d2 - 1.0f;
    const float w = (1.5625f * w_b * w_b - 0.5625f) * (w_a * w_a);
    ar += static_cast<float>(px & 0xFFu) * w;
    ag += static_cast<float>((px >> 8u) & 0xFFu) * w;
    ab += static_cast<float>((px >> 16u) & 0xFFu) * w;
    aw += w;
}

[[nodiscard]] inline float color_delta_max(std::uint32_t a, std::uint32_t b) noexcept {
    const int dr = std::abs(static_cast<int>(a & 0xFFu) - static_cast<int>(b & 0xFFu));
    const int dg = std::abs(static_cast<int>((a >> 8u) & 0xFFu) - static_cast<int>((b >> 8u) & 0xFFu));
    const int db = std::abs(static_cast<int>((a >> 16u) & 0xFFu) - static_cast<int>((b >> 16u) & 0xFFu));
    return static_cast<float>(std::max(dr, std::max(dg, db))) * (1.0f / 255.0f);
}

[[nodiscard]] inline std::uint32_t blend_px(std::uint32_t a, std::uint32_t b, float t) noexcept {
    const int wb = std::clamp(static_cast<int>(t * 256.0f + 0.5f), 0, 256);
    return lerp_rgba(a, b, wb);
}

// Directionally Localized Anti-Aliasing (DLAA): smooths stair-steps along shallow, steep,
// and 45-degree diagonal edges while keeping straight 1px UI/text stems sharp.
[[nodiscard]] inline std::uint32_t sample_dlaa(
    const std::uint32_t *src, const float *luma, int w, int h, int x, int y) noexcept {
    const auto at_px = [&](int px, int py) noexcept -> std::uint32_t {
        return src[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                   static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };
    const auto at_l = [&](int px, int py) noexcept -> float {
        return luma[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                    static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };

    const std::uint32_t c_m = at_px(x, y);
    const float l_m = at_l(x, y);
    const float l_n = at_l(x, y - 1), l_s = at_l(x, y + 1);
    const float l_w = at_l(x - 1, y), l_e = at_l(x + 1, y);

    // Long 5-tap averages along H and V detect pixels deviating from a long edge line.
    const float long_h = (at_l(x - 2, y) + l_w + l_m + l_e + at_l(x + 2, y)) * 0.2f;
    const float long_v = (at_l(x, y - 2) + l_n + l_m + l_s + at_l(x, y + 2)) * 0.2f;

    const float span_v = std::abs(l_n - l_s);
    const float span_h = std::abs(l_w - l_e);
    const float hp_v = std::abs(l_n + l_s - 2.0f * l_m);
    const float hp_h = std::abs(l_w + l_e - 2.0f * l_m);

    // Reject symmetric 1px isolated tips/crossbars when blending perpendicular to the stem.
    const bool sym_h_spike = (l_w < l_m - 0.04f && l_e < l_m - 0.04f) || (l_w > l_m + 0.04f && l_e > l_m + 0.04f);
    const bool sym_v_spike = (l_n < l_m - 0.04f && l_s < l_m - 0.04f) || (l_n > l_m + 0.04f && l_s > l_m + 0.04f);

    float w_v = 0.0f;
    if (!sym_h_spike && (span_v > 0.05f || hp_v > 0.08f)) {
        const float ratio_h = std::abs(long_h - l_m) / std::max(std::max(span_v, hp_v * 0.5f), 1e-4f);
        w_v = std::clamp(ratio_h * 0.65f, 0.0f, 0.5f);
    }
    float w_h = 0.0f;
    if (!sym_v_spike && (span_h > 0.05f || hp_h > 0.08f)) {
        const float ratio_v = std::abs(long_v - l_m) / std::max(std::max(span_h, hp_h * 0.5f), 1e-4f);
        w_h = std::clamp(ratio_v * 0.65f, 0.0f, 0.5f);
    }

    // Subtle short-edge smoothing only on asymmetric kinks (never blurs 1px H/V text stems).
    if (!sym_h_spike && !sym_v_spike) {
        const float short_h = std::clamp((hp_v - 0.14f) * 2.0f, 0.0f, 0.25f) * std::clamp(1.0f - hp_h * 3.0f, 0.0f, 1.0f);
        const float short_v = std::clamp((hp_h - 0.14f) * 2.0f, 0.0f, 0.25f) * std::clamp(1.0f - hp_v * 3.0f, 0.0f, 1.0f);
        w_v = std::max(w_v, short_h);
        w_h = std::max(w_h, short_v);
    }

    const float w_sum = w_v + w_h;
    if (w_sum <= 1e-4f) return c_m;

    // Pick the neighbor on the side matching the long-edge line (toward `long_h` / `long_v`).
    const bool v_bright = long_h > l_m;
    const bool h_bright = long_v > l_m;
    const std::uint32_t nbr_v = ((l_n > l_s) == v_bright) ? at_px(x, y - 1) : at_px(x, y + 1);
    const std::uint32_t nbr_h = ((l_w > l_e) == h_bright) ? at_px(x - 1, y) : at_px(x + 1, y);
    const float blend = std::min(0.5f, std::max(w_v, w_h));
    const float fv = w_v / w_sum;
    const float fh = w_h / w_sum;
    const float r0 = static_cast<float>(c_m & 0xFFu);
    const float g0 = static_cast<float>((c_m >> 8u) & 0xFFu);
    const float b0 = static_cast<float>((c_m >> 16u) & 0xFFu);
    const float rn = static_cast<float>(nbr_v & 0xFFu) * fv + static_cast<float>(nbr_h & 0xFFu) * fh;
    const float gn = static_cast<float>((nbr_v >> 8u) & 0xFFu) * fv + static_cast<float>((nbr_h >> 8u) & 0xFFu) * fh;
    const float bn = static_cast<float>((nbr_v >> 16u) & 0xFFu) * fv + static_cast<float>((nbr_h >> 16u) & 0xFFu) * fh;
    const auto r = static_cast<std::uint32_t>(std::clamp(static_cast<int>(r0 + (rn - r0) * blend + 0.5f), 0, 255));
    const auto g = static_cast<std::uint32_t>(std::clamp(static_cast<int>(g0 + (gn - g0) * blend + 0.5f), 0, 255));
    const auto b = static_cast<std::uint32_t>(std::clamp(static_cast<int>(b0 + (bn - b0) * blend + 0.5f), 0, 255));
    return r | (g << 8u) | (b << 16u) | 0xFF000000u;
}

// Analytic trapezoidal coverage for a pixel at distance `d_in` from the inward crossing end of a run of length `span`.
[[nodiscard]] inline float morph_trap_area(int d_in, int span) noexcept {
    if (span <= 0) return 0.0f;
    const float inv_span = 1.0f / static_cast<float>(span);
    const float t0 = static_cast<float>(d_in) * inv_span;
    const float t1 = static_cast<float>(d_in + 1) * inv_span;
    if (t0 >= 0.5f) return 0.0f;
    const float u0 = 0.5f - t0;
    const float u1 = std::max(0.0f, 0.5f - t1);
    const float frac = (std::min(t1, 0.5f) - t0) * static_cast<float>(span);
    return 0.5f * (u0 + u1) * frac;
}

// Morphological Anti-Aliasing (MLAA) & Single-pass SMAA 1x (color-edge + local contrast + corner preservation).
[[nodiscard]] inline std::uint32_t sample_morph_aa(
    const std::uint32_t *src, const float *luma, int w, int h, int x, int y, bool smaa) noexcept {
    const auto at_px = [&](int px, int py) noexcept -> std::uint32_t {
        return src[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                   static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };
    const auto diff_fn = [&](int ax, int ay, int bx, int by) noexcept -> float {
        if (smaa) return color_delta_max(at_px(ax, ay), at_px(bx, by));
        return std::abs(luma[static_cast<std::size_t>(std::clamp(ay, 0, h - 1)) * w +
                             static_cast<std::size_t>(std::clamp(ax, 0, w - 1))] -
                        luma[static_cast<std::size_t>(std::clamp(by, 0, h - 1)) * w +
                             static_cast<std::size_t>(std::clamp(bx, 0, w - 1))]);
    };
    const float thr = smaa ? 0.055f : 0.065f;
    const int max_steps = smaa ? 16 : 12;

    const auto has_boundary_edge = [&](int ax, int ay, int bx, int by) noexcept -> bool {
        const float d = diff_fn(ax, ay, bx, by);
        if (d < thr) return false;
        if (!smaa) return true;
        // Local contrast adaptation suppresses weaker edges adjacent to a strong edge.
        const int dx = bx - ax;
        const int dy = by - ay;
        const float d_prev = diff_fn(ax - dx, ay - dy, ax, ay);
        const float d_next = diff_fn(bx, by, bx + dx, by + dy);
        return d >= 0.45f * std::max(d_prev, d_next);
    };

    const auto morph_weight = [&](int nx, int ny, int tx, int ty) noexcept -> float {
        // Boundary runs between (x, y) and (x + nx, y + ny) along tangent (tx, ty).
        if (!has_boundary_edge(x, y, x + nx, y + ny)) return 0.0f;

        int dl = 0;
        bool l_in = false, l_out = false;
        for (int il = 1; il <= max_steps; ++il) {
            const int prev_x = x - tx * (il - 1);
            const int prev_y = y - ty * (il - 1);
            const int px = x - tx * il;
            const int py = y - ty * il;
            const bool c_in = has_boundary_edge(prev_x, prev_y, px, py);
            const bool c_out = has_boundary_edge(prev_x + nx, prev_y + ny, px + nx, py + ny);
            const bool keep = has_boundary_edge(px, py, px + nx, py + ny);
            if (!keep || c_in || c_out) {
                l_in = c_in;
                l_out = c_out;
                break;
            }
            dl = il;
        }

        int dr = 0;
        bool r_in = false, r_out = false;
        for (int ir = 1; ir <= max_steps; ++ir) {
            const int prev_x = x + tx * (ir - 1);
            const int prev_y = y + ty * (ir - 1);
            const int px = x + tx * ir;
            const int py = y + ty * ir;
            const bool c_in = has_boundary_edge(prev_x, prev_y, px, py);
            const bool c_out = has_boundary_edge(prev_x + nx, prev_y + ny, px + nx, py + ny);
            const bool keep = has_boundary_edge(px, py, px + nx, py + ny);
            if (!keep || c_in || c_out) {
                r_in = c_in;
                r_out = c_out;
                break;
            }
            dr = ir;
        }

        const int span = dl + dr + 1;
        const bool l_only_in = l_in && !l_out;
        const bool l_only_out = !l_in && l_out;
        const bool r_only_in = r_in && !r_out;
        const bool r_only_out = !r_in && r_out;

        float area = 0.0f;
        if (l_only_in && r_only_out) {
            area = morph_trap_area(dl, span);
        } else if (r_only_in && l_only_out) {
            area = morph_trap_area(dr, span);
        } else if (!smaa && span >= 3 && l_only_in && r_only_in) {
            // MLAA gently softens wide U-shape curves; SMAA 1x keeps 90-degree UI corners crisp.
            area = morph_trap_area(std::min(dl, dr), span) * 0.25f;
        }
        return std::clamp(area, 0.0f, 0.5f);
    };

    const float wn = morph_weight(0, -1, 1, 0);
    const float ws = morph_weight(0,  1, 1, 0);
    const float ww = morph_weight(-1, 0, 0, 1);
    const float we = morph_weight( 1, 0, 0, 1);
    const float sum = wn + ws + ww + we;
    const std::uint32_t c_m = at_px(x, y);
    if (sum <= 1e-4f) return c_m;

    // Symmetric multi-edge blending avoids biasing 45-degree diagonals toward one axis.
    const float scale = (sum > 0.5f) ? (0.5f / sum) : 1.0f;
    const float wm = 1.0f - sum * scale;
    const auto mix_ch = [&](int shift) -> std::uint32_t {
        const float v =
            static_cast<float>((c_m >> shift) & 0xFFu) * wm +
            static_cast<float>((at_px(x, y - 1) >> shift) & 0xFFu) * (wn * scale) +
            static_cast<float>((at_px(x, y + 1) >> shift) & 0xFFu) * (ws * scale) +
            static_cast<float>((at_px(x - 1, y) >> shift) & 0xFFu) * (ww * scale) +
            static_cast<float>((at_px(x + 1, y) >> shift) & 0xFFu) * (we * scale);
        return static_cast<std::uint32_t>(std::clamp(static_cast<int>(v + 0.5f), 0, 255));
    };
    return mix_ch(0) | (mix_ch(8) << 8u) | (mix_ch(16) << 16u) | 0xFF000000u;
}

// Normal Filter Anti-Aliasing (NFAA): Sobel edge-normal filter gated by diagonalness
// so 45-degree and shallow slopes smooth cleanly while 1px H/V text stems stay sharp.
[[nodiscard]] inline std::uint32_t sample_nfaa(
    const std::uint32_t *src, const float *luma, int w, int h, int x, int y) noexcept {
    const auto at_l = [&](int px, int py) noexcept -> float {
        return luma[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                    static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };
    const std::uint32_t c_m = src[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)];
    const float l_nw = at_l(x - 1, y - 1), l_n = at_l(x, y - 1), l_ne = at_l(x + 1, y - 1);
    const float l_w  = at_l(x - 1, y),                           l_e  = at_l(x + 1, y);
    const float l_sw = at_l(x - 1, y + 1), l_s = at_l(x, y + 1), l_se = at_l(x + 1, y + 1);

    const float gx = (l_ne + 2.0f * l_e + l_se) - (l_nw + 2.0f * l_w + l_sw);
    const float gy = (l_sw + 2.0f * l_s + l_se) - (l_nw + 2.0f * l_n + l_ne);
    const float grad_len = std::sqrt(gx * gx + gy * gy);
    if (grad_len < 0.24f) return c_m;

    const float nx = gx / grad_len;
    const float ny = gy / grad_len;
    const float diag = std::abs(nx) * std::abs(ny);
    if (diag < 0.05f) return c_m;

    const float strength = std::clamp((grad_len - 0.24f) * 1.4f, 0.0f, 1.0f) * std::clamp(diag * 2.5f, 0.0f, 1.0f);
    if (strength <= 1e-4f) return c_m;

    const float tx = -ny;
    const float ty = nx;
    const float fx = static_cast<float>(x);
    const float fy = static_cast<float>(y);
    const float s_off = 0.65f;
    const std::uint32_t t0 = sample_bilinear_clamped(src, w, h, fx + tx * s_off, fy + ty * s_off);
    const std::uint32_t t1 = sample_bilinear_clamped(src, w, h, fx - tx * s_off, fy - ty * s_off);
    const std::uint32_t t2 = sample_bilinear_clamped(src, w, h, fx + (nx * 0.5f + tx * 0.5f) * s_off, fy + (ny * 0.5f + ty * 0.5f) * s_off);
    const std::uint32_t t3 = sample_bilinear_clamped(src, w, h, fx + (nx * 0.5f - tx * 0.5f) * s_off, fy + (ny * 0.5f - ty * 0.5f) * s_off);

    const float r0 = static_cast<float>(c_m & 0xFFu);
    const float g0 = static_cast<float>((c_m >> 8u) & 0xFFu);
    const float b0 = static_cast<float>((c_m >> 16u) & 0xFFu);
    const float ra = (static_cast<float>(t0 & 0xFFu) + static_cast<float>(t1 & 0xFFu) +
                      static_cast<float>(t2 & 0xFFu) + static_cast<float>(t3 & 0xFFu)) * 0.25f;
    const float ga = (static_cast<float>((t0 >> 8u) & 0xFFu) + static_cast<float>((t1 >> 8u) & 0xFFu) +
                      static_cast<float>((t2 >> 8u) & 0xFFu) + static_cast<float>((t3 >> 8u) & 0xFFu)) * 0.25f;
    const float ba = (static_cast<float>((t0 >> 16u) & 0xFFu) + static_cast<float>((t1 >> 16u) & 0xFFu) +
                      static_cast<float>((t2 >> 16u) & 0xFFu) + static_cast<float>((t3 >> 16u) & 0xFFu)) * 0.25f;
    const float w_mix = 0.72f * strength;
    const auto r = static_cast<std::uint32_t>(std::clamp(static_cast<int>(r0 + (ra - r0) * w_mix + 0.5f), 0, 255));
    const auto g = static_cast<std::uint32_t>(std::clamp(static_cast<int>(g0 + (ga - g0) * w_mix + 0.5f), 0, 255));
    const auto b = static_cast<std::uint32_t>(std::clamp(static_cast<int>(b0 + (ba - b0) * w_mix + 0.5f), 0, 255));
    return r | (g << 8u) | (b << 16u) | 0xFF000000u;
}

// Quality edge-search FXAA (cardinal + diagonal 3x3, second-derivative orientation, endpoint search).
[[nodiscard]] inline std::uint32_t sample_fxaa_quality(
    const std::uint32_t *src, const float *luma, int w, int h, int x, int y, int aa_strength) noexcept {
    const auto at_px = [&](int px, int py) noexcept -> std::uint32_t {
        return src[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                   static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };
    const auto at_l = [&](int px, int py) noexcept -> float {
        return luma[static_cast<std::size_t>(std::clamp(py, 0, h - 1)) * w +
                    static_cast<std::size_t>(std::clamp(px, 0, w - 1))];
    };

    const std::uint32_t c_m = at_px(x, y);
    const float l_m = at_l(x, y);
    const float l_n = at_l(x, y - 1);
    const float l_s = at_l(x, y + 1);
    const float l_w = at_l(x - 1, y);
    const float l_e = at_l(x + 1, y);

    const float l_min = std::min(l_m, std::min(std::min(l_n, l_s), std::min(l_w, l_e)));
    const float l_max = std::max(l_m, std::max(std::max(l_n, l_s), std::max(l_w, l_e)));
    const float l_range = l_max - l_min;
    const float rel_thresh = aa_strength >= 2 ? 0.083f : 0.125f;
    if (l_range < std::max(0.0312f, l_max * rel_thresh)) return c_m;

    const float l_nw = at_l(x - 1, y - 1);
    const float l_ne = at_l(x + 1, y - 1);
    const float l_sw = at_l(x - 1, y + 1);
    const float l_se = at_l(x + 1, y + 1);

    const float edge_horz = std::abs(l_nw + l_sw - 2.0f * l_w) +
                            2.0f * std::abs(l_n + l_s - 2.0f * l_m) +
                            std::abs(l_ne + l_se - 2.0f * l_e);
    const float edge_vert = std::abs(l_nw + l_ne - 2.0f * l_n) +
                            2.0f * std::abs(l_w + l_e - 2.0f * l_m) +
                            std::abs(l_sw + l_se - 2.0f * l_s);
    const bool is_horz = edge_horz >= edge_vert;

    const float luma1 = is_horz ? l_n : l_w;
    const float luma2 = is_horz ? l_s : l_e;
    const float g1 = std::abs(luma1 - l_m);
    const float g2 = std::abs(luma2 - l_m);
    const bool steep1 = g1 >= g2;
    const float grad_scaled = 0.25f * std::max(g1, g2);
    const float step = steep1 ? -1.0f : 1.0f;
    const float luma_local_avg = 0.5f * ((steep1 ? luma1 : luma2) + l_m);

    const float ox = is_horz ? 0.0f : step;
    const float oy = is_horz ? step : 0.0f;
    const float tx = is_horz ? 1.0f : 0.0f;
    const float ty = is_horz ? 0.0f : 1.0f;
    const auto sample_luma = [&](float fx, float fy) noexcept -> float {
        const float cx = std::clamp(fx, 0.0f, static_cast<float>(w - 1));
        const float cy = std::clamp(fy, 0.0f, static_cast<float>(h - 1));
        const int x0 = static_cast<int>(cx);
        const int y0 = static_cast<int>(cy);
        const int x1 = std::min(x0 + 1, w - 1);
        const int y1 = std::min(y0 + 1, h - 1);
        const float fx_t = cx - static_cast<float>(x0);
        const float fy_t = cy - static_cast<float>(y0);
        const float top = luma[y0 * w + x0] + (luma[y0 * w + x1] - luma[y0 * w + x0]) * fx_t;
        const float bot = luma[y1 * w + x0] + (luma[y1 * w + x1] - luma[y1 * w + x0]) * fx_t;
        return top + (bot - top) * fy_t;
    };

    constexpr float kSearchSteps[5] = {1.0f, 1.5f, 2.0f, 2.0f, 4.0f};
    const float base_x = static_cast<float>(x) + 0.5f * ox;
    const float base_y = static_cast<float>(y) + 0.5f * oy;
    float d1 = 1.0f, d2 = 1.0f;
    float end1 = 0.0f, end2 = 0.0f;
    bool reached1 = false, reached2 = false;
    for (float st : kSearchSteps) {
        if (!reached1) {
            end1 = sample_luma(base_x - tx * d1, base_y - ty * d1) - luma_local_avg;
            reached1 = std::abs(end1) >= grad_scaled;
            if (!reached1) d1 += st;
        }
        if (!reached2) {
            end2 = sample_luma(base_x + tx * d2, base_y + ty * d2) - luma_local_avg;
            reached2 = std::abs(end2) >= grad_scaled;
            if (!reached2) d2 += st;
        }
        if (reached1 && reached2) break;
    }

    const bool closer1 = d1 < d2;
    const float dist_final = std::min(d1, d2);
    const float span = std::max(d1 + d2, 1.0f);
    const bool good_span = ((closer1 ? end1 : end2) < 0.0f) != ((l_m - luma_local_avg) < 0.0f);
    const float edge_offset = good_span ? std::max(0.0f, 0.5f - dist_final / span) : 0.0f;

    const float avg_luma = (2.0f * (l_n + l_s + l_w + l_e) + (l_nw + l_ne + l_sw + l_se)) * (1.0f / 12.0f);
    const float sub_raw = std::clamp(std::abs(avg_luma - l_m) / l_range, 0.0f, 1.0f);
    const float sub_smooth = (-2.0f * sub_raw + 3.0f) * sub_raw * sub_raw;
    const float sub_amt = aa_strength >= 2 ? 0.50f : 0.30f;
    const float final_offset = std::max(edge_offset, sub_smooth * sub_smooth * sub_amt);
    if (final_offset <= 1e-4f) return c_m;

    return sample_bilinear_clamped(
        src, w, h, static_cast<float>(x) + ox * final_offset, static_cast<float>(y) + oy * final_offset);
}

[[nodiscard]] inline std::uint32_t sample_aa_mode(
    const std::uint32_t *src, const float *luma, int w, int h, int x, int y, AntiAliasingMode mode) noexcept {
    switch (mode) {
    case AntiAliasingMode::FxaaQuality:
        return sample_fxaa_quality(src, luma, w, h, x, y, 2);
    case AntiAliasingMode::Dlaa:
        return sample_dlaa(src, luma, w, h, x, y);
    case AntiAliasingMode::Mlaa:
        return sample_morph_aa(src, luma, w, h, x, y, false);
    case AntiAliasingMode::Nfaa:
        return sample_nfaa(src, luma, w, h, x, y);
    case AntiAliasingMode::Cmaa2:
    case AntiAliasingMode::SmaaUltra:
    case AntiAliasingMode::Smaa1x:
    default:
        return sample_morph_aa(src, luma, w, h, x, y, true);
    }
}

} // namespace

void FrameInterpolator::prepare_motion(const std::uint32_t *prev, const std::uint32_t *curr, int width, int height) {
    width_ = width;
    height_ = height;
    blocks_x_ = (width + kBlockSize - 1) / kBlockSize;
    blocks_y_ = (height + kBlockSize - 1) / kBlockSize;
    mvs_.assign(static_cast<std::size_t>(blocks_x_ * blocks_y_), BlockMv{});
    scene_cut_ = false;
    if (prev == nullptr || curr == nullptr) return;

    int high_diff_blocks = 0;
    for (int by_i = 0; by_i < blocks_y_; ++by_i) {
        const int by = by_i * kBlockSize;
        for (int bx_i = 0; bx_i < blocks_x_; ++bx_i) {
            const int bx = bx_i * kBlockSize;
            const int sad0 = block_sad(prev, curr, width, height, bx, by, 0, 0);
            // Guard static UI/text and tiny sub-pixel shimmer from false motion vectors.
            if (sad0 <= 64 * 12) continue;

            int best_sad = sad0;
            int best_dx = 0;
            int best_dy = 0;
            for (int step = 4; step >= 1; step >>= 1) {
                const int cx = best_dx;
                const int cy = best_dy;
                for (int oy = -step; oy <= step; oy += step) {
                    for (int ox = -step; ox <= step; ox += step) {
                        if (ox == 0 && oy == 0) continue;
                        const int nx = cx + ox;
                        const int ny = cy + oy;
                        if (std::abs(nx) > kSearchRadius || std::abs(ny) > kSearchRadius) continue;
                        const int s = block_sad(prev, curr, width, height, bx, by, nx, ny);
                        if (s < best_sad) {
                            best_sad = s;
                            best_dx = nx;
                            best_dy = ny;
                        }
                    }
                }
            }

            if (best_sad > 64 * 90) ++high_diff_blocks;
            // Only accept motion vector if it beats static block meaningfully.
            if (best_sad * 5 < sad0 * 4) {
                mvs_[static_cast<std::size_t>(by_i * blocks_x_ + bx_i)] = {
                    static_cast<std::int8_t>(best_dx), static_cast<std::int8_t>(best_dy)};
            }
        }
    }
    scene_cut_ = (high_diff_blocks * 100) > (blocks_x_ * blocks_y_ * 65);
}

void FrameInterpolator::synthesize(const std::uint32_t *prev, const std::uint32_t *curr, int width, int height,
    float t, std::vector<std::uint32_t> &out) const {
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out.resize(total);
    if (prev == nullptr || curr == nullptr) return;
    if (scene_cut_) {
        std::copy(t < 0.5f ? prev : curr, (t < 0.5f ? prev : curr) + total, out.data());
        return;
    }

    const int w_t = std::clamp(static_cast<int>(t * 256.0f + 0.5f), 0, 256);
    for (int y = 0; y < height; ++y) {
        const int by_i = std::min(y / kBlockSize, blocks_y_ - 1);
        for (int x = 0; x < width; ++x) {
            const int bx_i = std::min(x / kBlockSize, blocks_x_ - 1);
            const BlockMv mv = mvs_[static_cast<std::size_t>(by_i * blocks_x_ + bx_i)];
            if (mv.dx == 0 && mv.dy == 0) {
                out[static_cast<std::size_t>(y) * width + x] =
                    lerp_rgba(prev[static_cast<std::size_t>(y) * width + x],
                        curr[static_cast<std::size_t>(y) * width + x], w_t);
            } else {
                const float fx0 = static_cast<float>(x) - static_cast<float>(mv.dx) * t;
                const float fy0 = static_cast<float>(y) - static_cast<float>(mv.dy) * t;
                const float fx1 = static_cast<float>(x) + static_cast<float>(mv.dx) * (1.0f - t);
                const float fy1 = static_cast<float>(y) + static_cast<float>(mv.dy) * (1.0f - t);
                const std::uint32_t p0 = sample_bilinear_clamped(prev, width, height, fx0, fy0);
                const std::uint32_t p1 = sample_bilinear_clamped(curr, width, height, fx1, fy1);
                out[static_cast<std::size_t>(y) * width + x] = lerp_rgba(p0, p1, w_t);
            }
        }
    }
}

struct Fsr1Upscaler::Impl {
    struct CoordMap {
        int idx{0};
        float frac{0.0f};
    };

    std::vector<std::thread> workers;
    std::mutex mutex;
    std::condition_variable cv_start;
    std::condition_variable cv_done;
    std::function<void(int, int)> task_fn;
    int total_workers{1};
    int generation{0};
    int pending{0};
    bool stop{false};

    int cached_src_w{0};
    int cached_src_h{0};
    int cached_dst_w{0};
    int cached_dst_h{0};
    std::vector<CoordMap> x_map;
    std::vector<CoordMap> y_map;
    std::vector<float> luma_buf;

    void ensure_tables(int src_w, int src_h, int dst_w, int dst_h) {
        luma_buf.resize(static_cast<std::size_t>(src_w) * static_cast<std::size_t>(src_h));
        if (cached_src_w == src_w && cached_src_h == src_h && cached_dst_w == dst_w && cached_dst_h == dst_h) return;
        cached_src_w = src_w;
        cached_src_h = src_h;
        cached_dst_w = dst_w;
        cached_dst_h = dst_h;
        x_map.resize(static_cast<std::size_t>(dst_w));
        y_map.resize(static_cast<std::size_t>(dst_h));
        const float sx_scale = static_cast<float>(src_w) / static_cast<float>(dst_w);
        const float sy_scale = static_cast<float>(src_h) / static_cast<float>(dst_h);
        for (int dx = 0; dx < dst_w; ++dx) {
            const float sx = (static_cast<float>(dx) + 0.5f) * sx_scale - 0.5f;
            const int ix = static_cast<int>(std::floor(sx));
            x_map[static_cast<std::size_t>(dx)] = {ix, sx - static_cast<float>(ix)};
        }
        for (int dy = 0; dy < dst_h; ++dy) {
            const float sy = (static_cast<float>(dy) + 0.5f) * sy_scale - 0.5f;
            const int iy = static_cast<int>(std::floor(sy));
            y_map[static_cast<std::size_t>(dy)] = {iy, sy - static_cast<float>(iy)};
        }
    }

    Impl() {
        const unsigned hw = std::thread::hardware_concurrency();
        total_workers = static_cast<int>(std::clamp(hw != 0u ? hw : 4u, 2u, 8u));
        for (int id = 1; id < total_workers; ++id) {
            workers.emplace_back([this, id] {
                int local_gen = 0;
                for (;;) {
                    std::function<void(int, int)> fn;
                    {
                        std::unique_lock<std::mutex> lock(mutex);
                        cv_start.wait(lock, [&] { return stop || generation != local_gen; });
                        if (stop) return;
                        local_gen = generation;
                        fn = task_fn;
                    }
                    fn(id, total_workers);
                    {
                        std::lock_guard<std::mutex> lock(mutex);
                        if (--pending == 0) cv_done.notify_one();
                    }
                }
            });
        }
    }

    ~Impl() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stop = true;
            ++generation;
        }
        cv_start.notify_all();
        for (auto &t : workers) {
            if (t.joinable()) t.join();
        }
    }

    void parallel_for_rows(int rows, const std::function<void(int, int)> &range_fn) {
        if (total_workers <= 1 || rows < 32) {
            range_fn(0, rows);
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            task_fn = [&](int wid, int nworkers) {
                const int r0 = (rows * wid) / nworkers;
                const int r1 = (rows * (wid + 1)) / nworkers;
                range_fn(r0, r1);
            };
            pending = total_workers - 1;
            ++generation;
        }
        cv_start.notify_all();
        range_fn(0, rows / total_workers);
        std::unique_lock<std::mutex> lock(mutex);
        cv_done.wait(lock, [&] { return pending == 0; });
    }
};

Fsr1Upscaler::Fsr1Upscaler() : impl_(new Impl()) {}
Fsr1Upscaler::~Fsr1Upscaler() { delete impl_; }

void Fsr1Upscaler::apply_aa(const std::uint32_t *src, int src_w, int src_h, std::vector<std::uint32_t> &out,
    AntiAliasingMode aa_mode) {
    if (src == nullptr || src_w <= 0 || src_h <= 0) return;
    impl_->ensure_tables(src_w, src_h, src_w, src_h);
    const std::size_t count = static_cast<std::size_t>(src_w) * static_cast<std::size_t>(src_h);
    out.resize(count);
    if (aa_mode == AntiAliasingMode::Off) {
        std::memcpy(out.data(), src, count * sizeof(std::uint32_t));
        return;
    }
    float *luma = impl_->luma_buf.data();
    impl_->parallel_for_rows(src_h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const std::uint32_t *srow = src + static_cast<std::size_t>(y) * src_w;
            float *lrow = luma + static_cast<std::size_t>(y) * src_w;
            for (int x = 0; x < src_w; ++x) lrow[x] = px_luma_f(srow[x]);
        }
    });
    impl_->parallel_for_rows(src_h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            std::uint32_t *row = out.data() + static_cast<std::size_t>(y) * src_w;
            for (int x = 0; x < src_w; ++x) {
                row[x] = sample_aa_mode(src, luma, src_w, src_h, x, y, aa_mode);
            }
        }
    });
}

void Fsr1Upscaler::upscale(const std::uint32_t *src, int src_w, int src_h, std::vector<std::uint32_t> &out,
    int dst_w, int dst_h, float sharpness, int aa_mode) {
    if (src == nullptr || src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) return;
    impl_->ensure_tables(src_w, src_h, dst_w, dst_h);

    const std::size_t src_count = static_cast<std::size_t>(src_w) * static_cast<std::size_t>(src_h);
    const std::size_t dst_count = static_cast<std::size_t>(dst_w) * static_cast<std::size_t>(dst_h);
    out.resize(dst_count);
    const bool apply_rcas = sharpness > 0.01f;
    if (apply_rcas) easu_buf_.resize(dst_count);
    std::uint32_t *easu_dst = apply_rcas ? easu_buf_.data() : out.data();
    float *luma = impl_->luma_buf.data();

    // Pass 0: Precompute normalized luma once per source frame.
    impl_->parallel_for_rows(src_h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const std::uint32_t *srow = src + static_cast<std::size_t>(y) * src_w;
            float *lrow = luma + static_cast<std::size_t>(y) * src_w;
            for (int x = 0; x < src_w; ++x) lrow[x] = px_luma_f(srow[x]);
        }
    });

    // Optional edge-directed antialiasing pass before EASU so diagonals upscale cleanly.
    const std::uint32_t *work_src = src;
    if (aa_mode > 0) {
        aa_buf_.resize(src_count);
        impl_->parallel_for_rows(src_h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                std::uint32_t *arow = aa_buf_.data() + static_cast<std::size_t>(y) * src_w;
                for (int x = 0; x < src_w; ++x) {
                    arow[x] = sample_aa_mode(src, luma, src_w, src_h, x, y, static_cast<AntiAliasingMode>(aa_mode));
                }
            }
        });
        impl_->parallel_for_rows(src_h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const std::uint32_t *arow = aa_buf_.data() + static_cast<std::size_t>(y) * src_w;
                float *lrow = luma + static_cast<std::size_t>(y) * src_w;
                for (int x = 0; x < src_w; ++x) lrow[x] = px_luma_f(arow[x]);
            }
        });
        work_src = aa_buf_.data();
    }

    const auto *xm = impl_->x_map.data();
    const auto *ym = impl_->y_map.data();

    // Pass 1: True AMD FSR 1.0 EASU (12-tap edge-aligned anisotropic Lanczos2),
    // or 4-tap rotated-grid supersampling when downsampling.
    const bool downsampling = (dst_w < src_w || dst_h < src_h);
    if (dst_w == src_w && dst_h == src_h) {
        std::memcpy(easu_dst, work_src, dst_count * sizeof(std::uint32_t));
    } else if (downsampling) {
        const float sx_scale = static_cast<float>(src_w) / static_cast<float>(dst_w);
        const float sy_scale = static_cast<float>(src_h) / static_cast<float>(dst_h);
        impl_->parallel_for_rows(dst_h, [&](int y0, int y1) {
            for (int dy = y0; dy < y1; ++dy) {
                const float cy = (static_cast<float>(dy) + 0.5f) * sy_scale - 0.5f;
                std::uint32_t *dst_row = easu_dst + static_cast<std::size_t>(dy) * dst_w;
                for (int dx = 0; dx < dst_w; ++dx) {
                    const float cx = (static_cast<float>(dx) + 0.5f) * sx_scale - 0.5f;
                    const std::uint32_t t0 = sample_bilinear_clamped(work_src, src_w, src_h, cx + 0.125f * sx_scale, cy + 0.375f * sy_scale);
                    const std::uint32_t t1 = sample_bilinear_clamped(work_src, src_w, src_h, cx - 0.125f * sx_scale, cy - 0.375f * sy_scale);
                    const std::uint32_t t2 = sample_bilinear_clamped(work_src, src_w, src_h, cx + 0.375f * sx_scale, cy - 0.125f * sy_scale);
                    const std::uint32_t t3 = sample_bilinear_clamped(work_src, src_w, src_h, cx - 0.375f * sx_scale, cy + 0.125f * sy_scale);
                    const std::uint32_t r = ((t0 & 0xFFu) + (t1 & 0xFFu) + (t2 & 0xFFu) + (t3 & 0xFFu) + 2u) >> 2u;
                    const std::uint32_t g = (((t0 >> 8u) & 0xFFu) + ((t1 >> 8u) & 0xFFu) + ((t2 >> 8u) & 0xFFu) + ((t3 >> 8u) & 0xFFu) + 2u) >> 2u;
                    const std::uint32_t b = (((t0 >> 16u) & 0xFFu) + ((t1 >> 16u) & 0xFFu) + ((t2 >> 16u) & 0xFFu) + ((t3 >> 16u) & 0xFFu) + 2u) >> 2u;
                    dst_row[dx] = r | (g << 8u) | (b << 16u) | 0xFF000000u;
                }
            }
        });
    } else {
        impl_->parallel_for_rows(dst_h, [&](int y0, int y1) {
            for (int dy = y0; dy < y1; ++dy) {
                const int iy = ym[dy].idx;
                const float fy = ym[dy].frac;
                const int ym1 = std::clamp(iy - 1, 0, src_h - 1);
                const int yr0 = std::clamp(iy, 0, src_h - 1);
                const int yr1 = std::clamp(iy + 1, 0, src_h - 1);
                const int yp2 = std::clamp(iy + 2, 0, src_h - 1);

                const std::uint32_t *sm1 = work_src + static_cast<std::size_t>(ym1) * src_w;
                const std::uint32_t *sr0 = work_src + static_cast<std::size_t>(yr0) * src_w;
                const std::uint32_t *sr1 = work_src + static_cast<std::size_t>(yr1) * src_w;
                const std::uint32_t *sp2 = work_src + static_cast<std::size_t>(yp2) * src_w;

                const float *lm1 = luma + static_cast<std::size_t>(ym1) * src_w;
                const float *lr0 = luma + static_cast<std::size_t>(yr0) * src_w;
                const float *lr1 = luma + static_cast<std::size_t>(yr1) * src_w;
                const float *lp2 = luma + static_cast<std::size_t>(yp2) * src_w;

                std::uint32_t *dst_row = easu_dst + static_cast<std::size_t>(dy) * dst_w;

                for (int dx = 0; dx < dst_w; ++dx) {
                    const int ix = xm[dx].idx;
                    const float fx = xm[dx].frac;

                    const int xm1 = std::clamp(ix - 1, 0, src_w - 1);
                    const int xr0 = std::clamp(ix, 0, src_w - 1);
                    const int xr1 = std::clamp(ix + 1, 0, src_w - 1);
                    const int xp2 = std::clamp(ix + 2, 0, src_w - 1);

                    // 12-tap cross around central 2x2 quad (f=sr0[xr0], g=sr0[xr1], j=sr1[xr0], k=sr1[xr1]).
                    const std::uint32_t pb = sm1[xr0], pc = sm1[xr1];
                    const std::uint32_t pe = sr0[xm1], pf = sr0[xr0], pg = sr0[xr1], ph = sr0[xp2];
                    const std::uint32_t pi = sr1[xm1], pj = sr1[xr0], pk = sr1[xr1], pl = sr1[xp2];
                    const std::uint32_t pn = sp2[xr0], po = sp2[xr1];

                    const float lb = lm1[xr0], lc = lm1[xr1];
                    const float le = lr0[xm1], lf = lr0[xr0], lg = lr0[xr1], lh = lr0[xp2];
                    const float li = lr1[xm1], lj = lr1[xr0], lk = lr1[xr1], ll = lr1[xp2];
                    const float ln = lp2[xr0], lo = lp2[xr1];

                    float dir_x = 0.0f, dir_y = 0.0f, len = 0.0f;
                    easu_set(dir_x, dir_y, len, (1.0f - fx) * (1.0f - fy), lb, le, lf, lg, lj);
                    easu_set(dir_x, dir_y, len, fx * (1.0f - fy), lc, lf, lg, lh, lk);
                    easu_set(dir_x, dir_y, len, (1.0f - fx) * fy, lf, li, lj, lk, ln);
                    easu_set(dir_x, dir_y, len, fx * fy, lg, lj, lk, ll, lo);

                    const float dir_sq = dir_x * dir_x + dir_y * dir_y;
                    if (dir_sq < (1.0f / 32768.0f)) {
                        dir_x = 1.0f;
                        dir_y = 0.0f;
                        len = 0.0f;
                    } else {
                        const float inv_d = 1.0f / std::sqrt(dir_sq);
                        dir_x *= inv_d;
                        dir_y *= inv_d;
                    }
                    len = std::clamp(len, 0.0f, 1.0f);
                    const float stretch = (dir_x * dir_x + dir_y * dir_y) / std::max(std::abs(dir_x), std::abs(dir_y));
                    const float len_across = 1.0f + (stretch - 1.0f) * len;
                    const float len_along = 1.0f - 0.5f * len;
                    const float lob = 0.5f - 0.25f * len;
                    const float clp = 1.0f / lob;

                    float ar = 0.0f, ag = 0.0f, ab = 0.0f, aw = 0.0f;
                    easu_tap(ar, ag, ab, aw, 0.0f - fx, -1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pb);
                    easu_tap(ar, ag, ab, aw, 1.0f - fx, -1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pc);
                    easu_tap(ar, ag, ab, aw, -1.0f - fx, 0.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pe);
                    easu_tap(ar, ag, ab, aw, 0.0f - fx, 0.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pf);
                    easu_tap(ar, ag, ab, aw, 1.0f - fx, 0.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pg);
                    easu_tap(ar, ag, ab, aw, 2.0f - fx, 0.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, ph);
                    easu_tap(ar, ag, ab, aw, -1.0f - fx, 1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pi);
                    easu_tap(ar, ag, ab, aw, 0.0f - fx, 1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pj);
                    easu_tap(ar, ag, ab, aw, 1.0f - fx, 1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pk);
                    easu_tap(ar, ag, ab, aw, 2.0f - fx, 1.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pl);
                    easu_tap(ar, ag, ab, aw, 0.0f - fx, 2.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, pn);
                    easu_tap(ar, ag, ab, aw, 1.0f - fx, 2.0f - fy, dir_x, dir_y, len_across, len_along, lob, clp, po);

                    const float inv_w = aw > 1e-4f ? (1.0f / aw) : 1.0f;
                    const auto clamp_2x2 = [&](int shift, float val) -> std::uint32_t {
                        const int v0 = static_cast<int>((pf >> shift) & 0xFFu);
                        const int v1 = static_cast<int>((pg >> shift) & 0xFFu);
                        const int v2 = static_cast<int>((pj >> shift) & 0xFFu);
                        const int v3 = static_cast<int>((pk >> shift) & 0xFFu);
                        const int lo_c = std::min(std::min(v0, v1), std::min(v2, v3));
                        const int hi_c = std::max(std::max(v0, v1), std::max(v2, v3));
                        return static_cast<std::uint32_t>(std::clamp(static_cast<int>(val + 0.5f), lo_c, hi_c));
                    };
                    dst_row[dx] = clamp_2x2(0, ar * inv_w) | (clamp_2x2(8, ag * inv_w) << 8u) |
                                  (clamp_2x2(16, ab * inv_w) << 16u) | 0xFF000000u;
                }
            }
        });
    }

    if (!apply_rcas) return;

    // Pass 2: True AMD FSR 1.0 RCAS (output space, per-channel safe negative lobe, gentlest across RGB).
    const float peak = 0.06f + (0.1875f - 0.06f) * std::clamp(sharpness, 0.0f, 1.0f);
    impl_->parallel_for_rows(dst_h, [&](int y0, int y1) {
        for (int dy = y0; dy < y1; ++dy) {
            const int ym_idx = std::max(0, dy - 1);
            const int yp_idx = std::min(dst_h - 1, dy + 1);
            const std::uint32_t *row_t = easu_dst + static_cast<std::size_t>(ym_idx) * dst_w;
            const std::uint32_t *row_m = easu_dst + static_cast<std::size_t>(dy) * dst_w;
            const std::uint32_t *row_b = easu_dst + static_cast<std::size_t>(yp_idx) * dst_w;
            std::uint32_t *dst_row = out.data() + static_cast<std::size_t>(dy) * dst_w;

            for (int dx = 0; dx < dst_w; ++dx) {
                const int xm_idx = std::max(0, dx - 1);
                const int xp_idx = std::min(dst_w - 1, dx + 1);
                const std::uint32_t c_m = row_m[dx];
                const std::uint32_t c_n = row_t[dx];
                const std::uint32_t c_s = row_b[dx];
                const std::uint32_t c_w = row_m[xm_idx];
                const std::uint32_t c_e = row_m[xp_idx];

                float safe_lobe = peak;
                for (int shift = 0; shift <= 16; shift += 8) {
                    const float e = static_cast<float>((c_m >> shift) & 0xFFu) * (1.0f / 255.0f);
                    const float n = static_cast<float>((c_n >> shift) & 0xFFu) * (1.0f / 255.0f);
                    const float s = static_cast<float>((c_s >> shift) & 0xFFu) * (1.0f / 255.0f);
                    const float w = static_cast<float>((c_w >> shift) & 0xFFu) * (1.0f / 255.0f);
                    const float ea = static_cast<float>((c_e >> shift) & 0xFFu) * (1.0f / 255.0f);
                    const float mn = std::min(e, std::min(std::min(n, s), std::min(w, ea)));
                    const float mx = std::max(e, std::max(std::max(n, s), std::max(w, ea)));
                    const float hit_min = mn / std::max(4.0f * mx, 1e-5f);
                    const float hit_max = (1.0f - mx) / std::max(4.0f * (1.0f - mn), 1e-5f);
                    safe_lobe = std::min(safe_lobe, std::min(hit_min, hit_max));
                }
                const float lobe = -std::max(safe_lobe, 0.0f);
                const float rcp_l = 1.0f / (1.0f + 4.0f * lobe);

                const auto apply_ch = [&](int shift) -> std::uint32_t {
                    const float em = static_cast<float>((c_m >> shift) & 0xFFu);
                    const float sum4 = static_cast<float>(((c_n >> shift) & 0xFFu) + ((c_s >> shift) & 0xFFu) +
                        ((c_w >> shift) & 0xFFu) + ((c_e >> shift) & 0xFFu));
                    return static_cast<std::uint32_t>(std::clamp(static_cast<int>((em + lobe * sum4) * rcp_l + 0.5f), 0, 255));
                };
                dst_row[dx] = apply_ch(0) | (apply_ch(8) << 8u) | (apply_ch(16) << 16u) | 0xFF000000u;
            }
        }
    });
}

} // namespace p2_psp
