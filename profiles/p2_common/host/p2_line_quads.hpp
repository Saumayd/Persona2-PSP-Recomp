#pragma once

#include <algorithm>
#include <cmath>

namespace p2_psp::gpu {

// The GE draws lines and points one PSP pixel thick. A host line stays one
// output pixel thick, which above 1x internal resolution leaves gaps: Innocent
// Sin fills its dialogue box with one line per row, so at 3x two thirds of the
// box went missing. These emit two triangles covering whole PSP pixels.
//
// Vertices are in clip space: x and y scaled by w, over a 480x272 screen.
inline constexpr float kPixelClipX = 2.0f / 480.0f;
inline constexpr float kPixelClipY = 2.0f / 272.0f;

template <typename Vertex, typename Emit>
void emit_quad(const Vertex &a, const Vertex &b, float dx, float dy, Emit &&emit) {
    Vertex a2 = a;
    Vertex b2 = b;
    a2.x += dx * a.w;
    a2.y += dy * a.w;
    b2.x += dx * b.w;
    b2.y += dy * b.w;
    emit(a);
    emit(b);
    emit(a2);
    emit(b);
    emit(b2);
    emit(a2);
}

// snap: 2D draws give whole PSP pixels, so a flat line fills exactly its row.
template <typename Vertex, typename Emit>
void emit_line_quad(Vertex a, Vertex b, bool snap, Emit &&emit) {
    const auto screen_x = [](const Vertex &v) { return (v.w != 0.0f ? v.x / v.w : v.x) * 240.0f + 240.0f; };
    const auto screen_y = [](const Vertex &v) { return 136.0f - (v.w != 0.0f ? v.y / v.w : v.y) * 136.0f; };
    const float width = std::abs(screen_x(b) - screen_x(a));
    const float height = std::abs(screen_y(b) - screen_y(a));
    const bool flat = width >= height;
    // Undo the rounding of the trip through clip space before taking the floor.
    constexpr float kEpsilon = 1.0f / 256.0f;
    if (snap && flat && height < kEpsilon) {
        a.y = b.y = 1.0f - std::floor(screen_y(a) + kEpsilon) * kPixelClipY;
    } else if (snap && !flat && width < kEpsilon) {
        a.x = b.x = std::floor(screen_x(a) + kEpsilon) * kPixelClipX - 1.0f;
    }
    if (flat) emit_quad(a, b, 0.0f, -kPixelClipY, emit);
    else emit_quad(a, b, kPixelClipX, 0.0f, emit);
}

template <typename Vertex, typename Emit>
void emit_point_quad(const Vertex &point, Emit &&emit) {
    Vertex right = point;
    right.x += kPixelClipX * point.w;
    emit_quad(point, right, 0.0f, -kPixelClipY, emit);
}

} // namespace p2_psp::gpu
