#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace p2_psp::gpu {

// High-DPI overlay font atlas (16 cols x 6 rows covering ASCII 0x20..0x7E).
// Uses crisp Windows GDI TrueType Consolas rasterization on Windows, and a smooth
// supersampled SDF-like fallback from the compact 8x8 bitmap font everywhere else.
inline constexpr int kOverlayFontCell = 32;
inline constexpr int kOverlayFontCols = 16;
inline constexpr int kOverlayFontRows = 6;
inline constexpr int kOverlayFontAtlasW = kOverlayFontCols * kOverlayFontCell; // 512
inline constexpr int kOverlayFontAtlasH = kOverlayFontRows * kOverlayFontCell; // 192

inline void build_overlay_font_atlas_r8(
    const std::array<std::array<std::uint8_t, 8>, 95> &fallback_8x8,
    std::vector<std::uint8_t> &out_r8) {
    out_r8.assign(static_cast<std::size_t>(kOverlayFontAtlasW) * static_cast<std::size_t>(kOverlayFontAtlasH), 0u);

#if defined(_WIN32)
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kOverlayFontAtlasW;
    bmi.bmiHeader.biHeight = -kOverlayFontAtlasH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screen_dc = GetDC(nullptr);
    HDC mem_dc = CreateCompatibleDC(screen_dc);
    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (screen_dc != nullptr) ReleaseDC(nullptr, screen_dc);
    if (mem_dc != nullptr && bmp != nullptr && bits != nullptr) {
        HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);
        HFONT font = CreateFontW(
            -30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        if (font == nullptr) {
            font = static_cast<HFONT>(GetStockObject(ANSI_FIXED_FONT));
        }
        HGDIOBJ old_font = SelectObject(mem_dc, font);
        RECT full{0, 0, kOverlayFontAtlasW, kOverlayFontAtlasH};
        FillRect(mem_dc, &full, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetBkMode(mem_dc, TRANSPARENT);
        SetTextColor(mem_dc, RGB(255, 255, 255));
        for (int ch = 0; ch < 95; ++ch) {
            const int gx = (ch % kOverlayFontCols) * kOverlayFontCell;
            const int gy = (ch / kOverlayFontCols) * kOverlayFontCell;
            RECT rc{gx, gy, gx + kOverlayFontCell, gy + kOverlayFontCell};
            wchar_t wc = static_cast<wchar_t>(0x20 + ch);
            DrawTextW(mem_dc, &wc, 1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        GdiFlush();
        const auto *px = static_cast<const std::uint32_t *>(bits);
        std::size_t lit = 0u;
        for (std::size_t i = 0; i < out_r8.size(); ++i) {
            const std::uint32_t p = px[i];
            const std::uint8_t r = static_cast<std::uint8_t>((p >> 16u) & 0xFFu);
            const std::uint8_t g = static_cast<std::uint8_t>((p >> 8u) & 0xFFu);
            const std::uint8_t b = static_cast<std::uint8_t>(p & 0xFFu);
            const std::uint8_t v = static_cast<std::uint8_t>((static_cast<int>(r) + static_cast<int>(g) + static_cast<int>(b)) / 3);
            out_r8[i] = v;
            if (v > 32u) ++lit;
        }
        SelectObject(mem_dc, old_font);
        SelectObject(mem_dc, old_bmp);
        if (font != nullptr) DeleteObject(font);
        DeleteObject(bmp);
        DeleteDC(mem_dc);
        if (lit > 500u) return;
    } else {
        if (bmp != nullptr) DeleteObject(bmp);
        if (mem_dc != nullptr) DeleteDC(mem_dc);
    }
#endif

    // Portable smooth bilinear + crisp threshold fallback from 8x8 bitmap font.
    for (int ch = 0; ch < 95; ++ch) {
        const auto &glyph = fallback_8x8[static_cast<std::size_t>(ch)];
        const int gx = (ch % kOverlayFontCols) * kOverlayFontCell;
        const int gy = (ch / kOverlayFontCols) * kOverlayFontCell;
        const auto sample = [&](int sx, int sy) -> float {
            if (sx < 0 || sx >= 8 || sy < 0 || sy >= 8) return 0.0f;
            return ((glyph[static_cast<std::size_t>(sy)] >> (7 - sx)) & 1u) ? 1.0f : 0.0f;
        };
        for (int y = 0; y < kOverlayFontCell; ++y) {
            const float fy = (static_cast<float>(y) + 0.5f) * (8.0f / static_cast<float>(kOverlayFontCell)) - 0.5f;
            const int y0 = static_cast<int>(std::floor(fy));
            const float wy = fy - static_cast<float>(y0);
            for (int x = 0; x < kOverlayFontCell; ++x) {
                const float fx = (static_cast<float>(x) + 0.5f) * (8.0f / static_cast<float>(kOverlayFontCell)) - 0.5f;
                const int x0 = static_cast<int>(std::floor(fx));
                const float wx = fx - static_cast<float>(x0);
                const float top = sample(x0, y0) * (1.0f - wx) + sample(x0 + 1, y0) * wx;
                const float bot = sample(x0, y0 + 1) * (1.0f - wx) + sample(x0 + 1, y0 + 1) * wx;
                const float d = top * (1.0f - wy) + bot * wy;
                const float s = std::clamp((d - 0.36f) / 0.28f, 0.0f, 1.0f);
                const float sm = s * s * (3.0f - 2.0f * s);
                out_r8[static_cast<std::size_t>(gy + y) * static_cast<std::size_t>(kOverlayFontAtlasW) +
                       static_cast<std::size_t>(gx + x)] = static_cast<std::uint8_t>(std::lround(sm * 255.0f));
            }
        }
    }
}

inline void build_overlay_font_atlas_rgba(
    const std::array<std::array<std::uint8_t, 8>, 95> &fallback_8x8,
    std::vector<std::uint32_t> &out_rgba) {
    std::vector<std::uint8_t> r8;
    build_overlay_font_atlas_r8(fallback_8x8, r8);
    out_rgba.resize(r8.size());
    for (std::size_t i = 0; i < r8.size(); ++i) {
        const std::uint32_t c = r8[i];
        out_rgba[i] = 0xFF000000u | c | (c << 8u) | (c << 16u);
    }
}

} // namespace p2_psp::gpu
