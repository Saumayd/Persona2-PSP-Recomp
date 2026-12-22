#pragma once

#include "p2_ge_state.hpp"

namespace p2_psp::gpu {

// GE blend factors 6 and 7 are twice the source alpha and its complement. Innocent
// Sin draws its field scenery with 6: vertex colour 0x80 is its neutral
// brightness, so losing the doubling halves the picture. Host blend units have
// no such factor, so the shader scales the colour itself.
enum class SourceScale : std::uint32_t { None, DoubleAlpha, InverseDoubleAlpha, Alpha, InverseAlpha };

// A source factor above the GE's own range; both hosts map it to one.
inline constexpr std::uint32_t kSourceFactorOne = 11u;

struct HostBlend {
    std::uint32_t source_factor{};
    std::uint32_t destination_factor{};
    SourceScale source_scale{SourceScale::None};
    bool double_alpha{}; // the shader's alpha output, which only the destination factor reads
};

[[nodiscard]] constexpr HostBlend host_blend(const BlendState &blend) noexcept {
    HostBlend host{blend.source_factor, blend.destination_factor};
    // Minimum, maximum and absolute difference ignore the factors.
    if (!blend.enabled || blend.equation > 2u) return host;
    host.double_alpha = blend.destination_factor == 6u || blend.destination_factor == 7u;
    if (host.double_alpha) host.destination_factor = blend.destination_factor - 4u;
    if (blend.source_factor == 6u) host.source_scale = SourceScale::DoubleAlpha;
    else if (blend.source_factor == 7u) host.source_scale = SourceScale::InverseDoubleAlpha;
    else if (host.double_alpha && blend.source_factor == 2u) host.source_scale = SourceScale::Alpha;
    else if (host.double_alpha && blend.source_factor == 3u) host.source_scale = SourceScale::InverseAlpha;
    if (host.source_scale != SourceScale::None) host.source_factor = kSourceFactorOne;
    return host;
}

} // namespace p2_psp::gpu
