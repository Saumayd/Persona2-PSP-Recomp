#include "p2_ge_blend.hpp"
#include "p2_line_quads.hpp"
#include "p2_postprocess.hpp"
#include "p2_texture_decode.hpp"
#include "p2_xbrz.hpp"

#include "psprecomp/guest_memory.hpp"

#include <cmath>
#include <iostream>
#include <vector>

namespace {

using namespace p2_psp::gpu;

int failures = 0;

void expect(bool condition, const char *what) {
    if (condition) return;
    std::cerr << "render_tests failed: " << what << '\n';
    ++failures;
}

struct TestVertex {
    float x, y, z, w;
};

TestVertex pixel(float x, float y) { return {x * kPixelClipX - 1.0f, 1.0f - y * kPixelClipY, 0.0f, 1.0f}; }

// The game recolours a sprite by rewriting its palette while entry 0 stays transparent.
void test_palette_changes_give_a_new_key() {
    psprecomp::GuestMemory memory;
    constexpr std::uint32_t kPixels = 0x08900000u;
    constexpr std::uint32_t kPalette = 0x08910000u;
    TextureState texture{};
    texture.enabled = true;
    texture.address = kPixels;
    texture.width = 16u;
    texture.height = 16u;
    texture.buffer_width = 16u;
    texture.format = TextureFormat::Clut4;
    texture.clut_address = kPalette;
    texture.clut_format = 3u;
    texture.clut_mask = 0xFFu;

    const auto original = texture_key(memory, texture);
    expect(original == texture_key(memory, texture), "the same palette keeps its key");
    memory.store32(kPalette + 5u * 4u, 0xFF112233u);
    const auto recoloured = texture_key(memory, texture);
    expect(recoloured != original, "a changed entry other than the first is noticed");
    memory.store32(kPalette + 5u * 4u, 0u);
    expect(texture_key(memory, texture) == original, "restoring the palette restores the key");
    memory.store32(kPalette + 16u * 4u, 0xFF112233u);
    expect(texture_key(memory, texture) == original, "an entry out of reach is ignored");

    texture.clut_offset = 1u;
    expect(texture_key(memory, texture) != original, "another 16-colour bank has its own key");
}

void test_doubled_alpha_factors() {
    const HostBlend scenery = host_blend({true, 6u, 3u, 0u, 0u, 0u});
    expect(scenery.source_scale == SourceScale::DoubleAlpha && scenery.source_factor == kSourceFactorOne &&
               scenery.destination_factor == 3u && !scenery.double_alpha,
        "twice the source alpha is scaled in the shader");
    const HostBlend destination = host_blend({true, 2u, 7u, 0u, 0u, 0u});
    expect(destination.source_scale == SourceScale::Alpha && destination.destination_factor == 3u &&
               destination.double_alpha,
        "a doubled destination factor keeps the plain source alpha");
    const HostBlend ordinary = host_blend({true, 2u, 3u, 0u, 0u, 0u});
    expect(ordinary.source_scale == SourceScale::None && ordinary.source_factor == 2u &&
               ordinary.destination_factor == 3u && !ordinary.double_alpha,
        "ordinary blending is left to the blend unit");
}

void test_flat_line_fills_its_row() {
    std::vector<TestVertex> out;
    emit_line_quad(pixel(0.0f, 200.0f), pixel(480.0f, 200.0f), true, [&](const TestVertex &v) { out.push_back(v); });
    expect(out.size() == 6u, "a line becomes two triangles");
    float top = 1000.0f, bottom = -1000.0f;
    for (const auto &v : out) {
        const float y = 136.0f - v.y * 136.0f;
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    expect(std::abs(top - 200.0f) < 0.01f && std::abs(bottom - 201.0f) < 0.01f, "a flat line covers one PSP row");
}

void test_upright_line_fills_its_column() {
    std::vector<TestVertex> out;
    emit_line_quad(pixel(37.0f, 10.0f), pixel(37.0f, 50.0f), true, [&](const TestVertex &v) { out.push_back(v); });
    float left = 1000.0f, right = -1000.0f;
    for (const auto &v : out) {
        const float x = v.x * 240.0f + 240.0f;
        left = std::min(left, x);
        right = std::max(right, x);
    }
    expect(std::abs(left - 37.0f) < 0.01f && std::abs(right - 38.0f) < 0.01f, "an upright line covers one PSP column");
}

void test_texture_scaler_is_opt_in() {
    expect(active_texture_scaler(static_cast<int>(TextureScalerMode::Off), true) == 0,
        "textures stay unscaled by default even when eligible for 2D filtering");
    expect(active_texture_scaler(static_cast<int>(TextureScalerMode::HdDetail2x), true) ==
               static_cast<int>(TextureScalerMode::HdDetail2x),
        "HD Detail 2x activates only when explicitly selected");
    expect(active_texture_scaler(static_cast<int>(TextureScalerMode::HdDetail2x), false) == 0,
        "ineligible textures skip HD Detail 2x");
    expect(active_texture_scaler(99, true) == 0, "unknown scaler modes fall back to off");

    const std::vector<std::uint32_t> src(16u, 0xFF804020u);
    std::vector<std::uint32_t> dst;
    int out_w = 0, out_h = 0;
    upscale_texture_2d(src.data(), 4, 4, static_cast<int>(TextureScalerMode::Off), dst, out_w, out_h);
    expect(dst.empty() && out_w == 4 && out_h == 4, "Off leaves texture dimensions untouched");
    upscale_texture_2d(src.data(), 4, 4, static_cast<int>(TextureScalerMode::HdDetail2x), dst, out_w, out_h);
    expect(dst.size() == 64u && out_w == 8 && out_h == 8, "HD Detail 2x doubles dimensions when selected");
}

void test_fsr_upscaler_aa_and_sharpening() {
    p2_psp::Fsr1Upscaler fsr;

    // Flat gray image remains exact through FXAA + EASU + RCAS.
    const std::vector<std::uint32_t> flat(32u * 32u, 0xFF785A3Cu);
    std::vector<std::uint32_t> out;
    fsr.upscale(flat.data(), 32, 32, out, 64, 64, 0.85f, 2);
    expect(out.size() == 64u * 64u && out[32u * 64u + 32u] == 0xFF785A3Cu,
        "FSR 1.0 + FXAA preserves flat colors identically");

    // 45-degree diagonal edge: AA + EASU produces smooth intermediate values rather than binary stair-steps.
    std::vector<std::uint32_t> diag(32u * 32u, 0xFF202020u);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            if (x > y) diag[static_cast<std::size_t>(y) * 32u + static_cast<std::size_t>(x)] = 0xFFE0E0E0u;
        }
    }
    std::vector<std::uint32_t> up_aa;
    std::vector<std::uint32_t> up_raw;
    fsr.upscale(diag.data(), 32, 32, up_aa, 64, 64, 0.60f, 2);
    fsr.upscale(diag.data(), 32, 32, up_raw, 64, 64, 0.0f, 0);
    int mid_aa = 0;
    bool neutral = true;
    for (std::uint32_t px : up_aa) {
        const int r = static_cast<int>(px & 0xFFu);
        const int g = static_cast<int>((px >> 8u) & 0xFFu);
        const int b = static_cast<int>((px >> 16u) & 0xFFu);
        if (r != g || g != b) neutral = false;
        if (r > 0x30 && r < 0xD0) ++mid_aa;
    }
    expect(neutral, "neutral diagonal stays neutral without chromatic fringing");
    expect(mid_aa > 40, "FXAA + EASU generates smooth anti-aliased transitions along diagonals");

    // RCAS actually increases local contrast on a 1px bright feature (unlike the old zero-weight bug).
    std::vector<std::uint32_t> detail(32u * 32u, 0xFF404040u);
    detail[16u * 32u + 16u] = 0xFF808080u;
    std::vector<std::uint32_t> no_rcas;
    std::vector<std::uint32_t> with_rcas;
    fsr.upscale(detail.data(), 32, 32, no_rcas, 32, 32, 0.0f, 0);
    fsr.upscale(detail.data(), 32, 32, with_rcas, 32, 32, 0.85f, 0);
    expect((with_rcas[16u * 32u + 16u] & 0xFFu) > (no_rcas[16u * 32u + 16u] & 0xFFu),
        "RCAS sharpens local contrast instead of evaluating to zero");

    // Downsampling path stays bounded and smooth without aliasing/black pixels.
    fsr.upscale(diag.data(), 32, 32, out, 16, 16, 0.45f, 1);
    int mid_down = 0;
    for (std::uint32_t px : out) {
        const int r = static_cast<int>(px & 0xFFu);
        if (r > 0x30 && r < 0xD0) ++mid_down;
    }
    expect(out.size() == 16u * 16u && mid_down > 8, "RGSS downsample anti-aliases diagonals");
}

void test_multiple_aa_modes() {
    p2_psp::Fsr1Upscaler fsr;

    // 45-degree diagonal edge: FXAA, DLAA, MLAA, and SMAA 1x all preserve flat colors and smooth diagonals.
    std::vector<std::uint32_t> diag(32u * 32u, 0xFF202020u);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            if (x > y) diag[static_cast<std::size_t>(y) * 32u + static_cast<std::size_t>(x)] = 0xFFE0E0E0u;
        }
    }
    const std::vector<std::uint32_t> flat(32u * 32u, 0xFF604080u);
    std::vector<std::uint32_t> out;

    for (const auto mode : {p2_psp::AntiAliasingMode::FxaaQuality, p2_psp::AntiAliasingMode::Dlaa,
                            p2_psp::AntiAliasingMode::Mlaa, p2_psp::AntiAliasingMode::Smaa1x,
                            p2_psp::AntiAliasingMode::Nfaa}) {
        fsr.apply_aa(flat.data(), 32, 32, out, mode);
        expect(out[16u * 32u + 16u] == 0xFF604080u, "AA mode preserves flat pixels");

        fsr.apply_aa(diag.data(), 32, 32, out, mode);
        int mid = 0;
        for (std::uint32_t px : out) {
            const int r = static_cast<int>(px & 0xFFu);
            if (r > 0x28 && r < 0xD8) ++mid;
        }
        expect(mid >= 12, "AA mode introduces anti-aliased transitions along a diagonal edge");
    }

    // Isoluminant red/blue diagonal: SMAA 1x color-edge detection catches it even when luma contrast is small.
    std::vector<std::uint32_t> iso(32u * 32u, 0xFF2020C0u);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            if (x > y) iso[static_cast<std::size_t>(y) * 32u + static_cast<std::size_t>(x)] = 0xFF804010u;
        }
    }
    fsr.apply_aa(iso.data(), 32, 32, out, p2_psp::AntiAliasingMode::Smaa1x);
    int blended_iso = 0;
    for (std::size_t i = 0; i < iso.size(); ++i) {
        if (out[i] != iso[i]) ++blended_iso;
    }
    expect(blended_iso >= 12, "SMAA 1x catches isoluminant color-edge diagonals");

    // 1px vertical stem and solid 90-degree box corners stay razor sharp in SMAA 1x and DLAA.
    std::vector<std::uint32_t> ui(32u * 32u, 0xFF101010u);
    for (int y = 6; y <= 24; ++y) ui[static_cast<std::size_t>(y) * 32u + 8u] = 0xFFF0F0F0u;
    for (int y = 8; y <= 20; ++y) {
        for (int x = 14; x <= 26; ++x) ui[static_cast<std::size_t>(y) * 32u + static_cast<std::size_t>(x)] = 0xFFF0F0F0u;
    }
    for (const auto mode : {p2_psp::AntiAliasingMode::Dlaa, p2_psp::AntiAliasingMode::Smaa1x,
                            p2_psp::AntiAliasingMode::Nfaa}) {
        fsr.apply_aa(ui.data(), 32, 32, out, mode);
        expect(out[15u * 32u + 8u] == 0xFFF0F0F0u && out[15u * 32u + 7u] == 0xFF101010u,
            "1px vertical UI stem stays crisp");
    }
    fsr.apply_aa(ui.data(), 32, 32, out, p2_psp::AntiAliasingMode::Smaa1x);
    expect(out[8u * 32u + 14u] == 0xFFF0F0F0u && out[8u * 32u + 26u] == 0xFFF0F0F0u,
        "SMAA 1x keeps 90-degree UI box corners crisp");
}

} // namespace

int main() {
    test_palette_changes_give_a_new_key();
    test_doubled_alpha_factors();
    test_flat_line_fills_its_row();
    test_upright_line_fills_its_column();
    test_texture_scaler_is_opt_in();
    test_fsr_upscaler_aa_and_sharpening();
    test_multiple_aa_modes();
    if (failures == 0) std::cout << "render_tests: OK\n";
    return failures == 0 ? 0 : 1;
}
