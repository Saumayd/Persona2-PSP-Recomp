#include "p2_ge_blend.hpp"
#include "p2_line_quads.hpp"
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

} // namespace

int main() {
    test_palette_changes_give_a_new_key();
    test_doubled_alpha_factors();
    test_flat_line_fills_its_row();
    test_upright_line_fills_its_column();
    test_texture_scaler_is_opt_in();
    if (failures == 0) std::cout << "render_tests: OK\n";
    return failures == 0 ? 0 : 1;
}
