#include "p2_d3d11_gpu.hpp"
#include "p2_ge_blend.hpp"
#include "p2_line_quads.hpp"
#include "p2_prompt_glyphs.hpp"
#include "p2_soft_gpu.hpp"
#include "p2_texture_decode.hpp"
#include "p2_xbrz.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <unordered_map>

#if defined(P2_HAS_SDL3)
#include <SDL3/SDL.h>
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#endif

namespace p2_psp::gpu {
namespace {

constexpr std::uint32_t kNativeW = 480u;
constexpr std::uint32_t kNativeH = 272u;
constexpr std::size_t kMaxGpuTextures = 768u;
constexpr std::uint32_t kDynamicVbCapacity = 65536u;

#if defined(_WIN32)

// Compact, crisp 8x8 ASCII bitmap font (codes 0x20..0x7E) rendered cleanly into a GPU texture.
// Each byte encodes 8 horizontal pixels (bit 7 = leftmost).
constexpr std::array<std::array<std::uint8_t, 8>, 95> kFont8x8{{
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, // ' '
    {{0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}}, // '!'
    {{0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}}, // '"'
    {{0x24,0x7E,0x24,0x24,0x7E,0x24,0x00,0x00}}, // '#'
    {{0x18,0x3E,0x58,0x3C,0x1A,0x7C,0x18,0x00}}, // '$'
    {{0x62,0x64,0x08,0x10,0x26,0x46,0x00,0x00}}, // '%'
    {{0x30,0x48,0x30,0x5A,0x44,0x3A,0x00,0x00}}, // '&'
    {{0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}}, // '\''
    {{0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}}, // '('
    {{0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}}, // ')'
    {{0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}}, // '*'
    {{0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}}, // '+'
    {{0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}}, // ','
    {{0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}}, // '-'
    {{0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}}, // '.'
    {{0x02,0x04,0x08,0x10,0x20,0x40,0x00,0x00}}, // '/'
    {{0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}}, // '0'
    {{0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}}, // '1'
    {{0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}}, // '2'
    {{0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}}, // '3'
    {{0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}}, // '4'
    {{0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}}, // '5'
    {{0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}}, // '6'
    {{0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}}, // '7'
    {{0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}}, // '8'
    {{0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}}, // '9'
    {{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}}, // ':'
    {{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}}, // ';'
    {{0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}}, // '<'
    {{0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}}, // '='
    {{0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}}, // '>'
    {{0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00}}, // '?'
    {{0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0x00}}, // '@'
    {{0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}}, // 'A'
    {{0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}}, // 'B'
    {{0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}}, // 'C'
    {{0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}}, // 'D'
    {{0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00}}, // 'E'
    {{0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00}}, // 'F'
    {{0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}}, // 'G'
    {{0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}}, // 'H'
    {{0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}}, // 'I'
    {{0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}}, // 'J'
    {{0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}}, // 'K'
    {{0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}}, // 'L'
    {{0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}}, // 'M'
    {{0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}}, // 'N'
    {{0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}}, // 'O'
    {{0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}}, // 'P'
    {{0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}}, // 'Q'
    {{0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}}, // 'R'
    {{0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}}, // 'S'
    {{0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}}, // 'T'
    {{0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}}, // 'U'
    {{0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}}, // 'V'
    {{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}}, // 'W'
    {{0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}}, // 'X'
    {{0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}}, // 'Y'
    {{0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}}, // 'Z'
    {{0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}}, // '['
    {{0x40,0x20,0x10,0x08,0x04,0x02,0x00,0x00}}, // '\\'
    {{0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}}, // ']'
    {{0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}}, // '^'
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00}}, // '_'
    {{0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}}, // '`'
    {{0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}}, // 'a'
    {{0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}}, // 'b'
    {{0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}}, // 'c'
    {{0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}}, // 'd'
    {{0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}}, // 'e'
    {{0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0x00}}, // 'f'
    {{0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}}, // 'g'
    {{0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}}, // 'h'
    {{0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}}, // 'i'
    {{0x0C,0x00,0x1C,0x0C,0x0C,0x6C,0x38,0x00}}, // 'j'
    {{0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}}, // 'k'
    {{0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}}, // 'l'
    {{0x00,0x00,0x66,0x7F,0x6B,0x63,0x63,0x00}}, // 'm'
    {{0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}}, // 'n'
    {{0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}}, // 'o'
    {{0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}}, // 'p'
    {{0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}}, // 'q'
    {{0x00,0x00,0x7C,0x66,0x60,0x60,0x60,0x00}}, // 'r'
    {{0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}}, // 's'
    {{0x30,0x30,0x7C,0x30,0x30,0x30,0x1C,0x00}}, // 't'
    {{0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}}, // 'u'
    {{0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}}, // 'v'
    {{0x00,0x00,0x63,0x63,0x6B,0x7F,0x36,0x00}}, // 'w'
    {{0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}}, // 'x'
    {{0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}}, // 'y'
    {{0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}}, // 'z'
    {{0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}}, // '{'
    {{0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}}, // '|'
    {{0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}}, // '}'
    {{0x00,0x32,0x4C,0x00,0x00,0x00,0x00,0x00}}, // '~'
}};

// HLSL Shaders compiled once at initialization via D3DCompile.
constexpr const char *kGeShaderHlsl = R"(
cbuffer GeConstants : register(b0) {
    uint4 flags0; // x: has_tex, y: tex_func, z: alpha_from_tex, w: clear_mode
    uint4 flags1; // x: alpha_test_enabled, y: alpha_func, z: alpha_ref, w: alpha_mask
    float4 tex_xform; // xy: uv scale, zw: uv offset
    uint4 flags2; // x: SourceScale, y: double the alpha output
};

struct VSIn {
    float4 pos : POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);

PSIn VSMain(VSIn input) {
    PSIn o;
    o.pos = input.pos;
    o.uv  = input.uv * tex_xform.xy + tex_xform.zw;
    o.col = input.col;
    return o;
}

bool alpha_passes(uint func, uint a, uint refv, uint maskv) {
    uint am = a & maskv;
    uint rm = refv & maskv;
    if (func == 0u) return false;
    if (func == 1u) return true;
    if (func == 2u) return am == rm;
    if (func == 3u) return am != rm;
    if (func == 4u) return am < rm;
    if (func == 5u) return am <= rm;
    if (func == 6u) return am > rm;
    if (func == 7u) return am >= rm;
    return true;
}

float4 PSMain(PSIn input) : SV_Target {
    if (flags0.w != 0u) {
        return input.col;
    }

    float4 out_col = input.col;
    if (flags0.x != 0u) {
        float4 texel = tex0.Sample(samp0, input.uv);
        float ta = (flags0.z != 0u) ? texel.a : 1.0f;

        if (flags0.z != 0u) {
            if (flags0.y == 0u || flags0.y == 2u) {
                out_col.a *= ta;
            } else if (flags0.y != 1u) {
                out_col.a = ta;
            }
        }

        if (flags1.x != 0u) {
            uint a_u8 = (uint)clamp(round(out_col.a * 255.0f), 0.0f, 255.0f);
            if (!alpha_passes(flags1.y, a_u8, flags1.z, flags1.w)) discard;
        }

        if (flags0.y == 0u) { // MODULATE
            out_col.rgb *= texel.rgb;
        } else if (flags0.y == 1u) { // DECAL
            out_col.rgb = lerp(out_col.rgb, texel.rgb, ta);
        } else if (flags0.y == 2u) { // BLEND
            out_col.rgb = out_col.rgb * (1.0f - texel.rgb) + texel.rgb;
        } else { // REPLACE / ADD fallback
            out_col.rgb = texel.rgb;
        }
    } else {
        if (flags1.x != 0u) {
            uint a_u8 = (uint)clamp(round(out_col.a * 255.0f), 0.0f, 255.0f);
            if (!alpha_passes(flags1.y, a_u8, flags1.z, flags1.w)) discard;
        }
    }

    // Source factors the blend unit lacks; the alpha feeds the destination factor.
    float src_alpha = clamp(out_col.a, 0.0f, 1.0f);
    float double_alpha = min(src_alpha * 2.0f, 1.0f);
    if (flags2.x == 1u) out_col.rgb *= src_alpha * 2.0f;
    else if (flags2.x == 2u) out_col.rgb *= 1.0f - double_alpha;
    else if (flags2.x == 3u) out_col.rgb *= src_alpha;
    else if (flags2.x == 4u) out_col.rgb *= 1.0f - src_alpha;
    if (flags2.y != 0u) out_col.a = double_alpha;

    return saturate(out_col);
}
)";

constexpr const char *kPostShaderHlsl = R"(
cbuffer PostConstants : register(b0) {
    float4 src_info;  // xy: 1/src_w, 1/src_h, zw: src_w, src_h
    float4 out_info;  // xy: dst_w, dst_h, z: shader_preset, w: interp_t
    float4 fsr_info;  // x: filter_mode (0:Near,1:Lin,2:FSR1 Bal,3:FSR1 Ultra,4:FSR1+AA), y: frame_gen_mode / aa_mode, z: pass_mode, w: sharp
    float4 aa_info;   // x: internal_scale (1..4), y: aa_active (0/1), z: max_mv_uv, w: aux_w_rcp_scale
};

struct VSIn {
    float2 pos : POSITION;
    float2 uv  : TEXCOORD0;
};

struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

Texture2D tex_curr : register(t0);
Texture2D tex_prev : register(t1);
Texture2D tex_aux  : register(t2);
SamplerState samp_lin : register(s0);

PSIn VSMain(VSIn input) {
    PSIn o;
    o.pos = float4(input.pos, 0.0f, 1.0f);
    o.uv  = input.uv;
    return o;
}

float luma(float3 c) {
    return dot(c, float3(0.299f, 0.587f, 0.114f));
}

float3 sample_src(float2 uv) {
    return tex_curr.SampleLevel(samp_lin, uv, 0.0f).rgb;
}

float3 sample_prev(float2 uv) {
    return tex_prev.SampleLevel(samp_lin, uv, 0.0f).rgb;
}

float4 sample_aux(float2 uv) {
    return tex_aux.SampleLevel(samp_lin, uv, 0.0f);
}

// Signed square-root encoding gives crisp <0.1px precision near zero while reaching +-64-80px fast pans in RGBA8.
float2 encode_mv(float2 mv_uv, float max_mv) {
    float2 n = clamp(mv_uv / max(max_mv, 1e-5f), float2(-1.0f, -1.0f), float2(1.0f, 1.0f));
    return sign(n) * sqrt(abs(n)) * 0.5f + 0.5f;
}

float2 decode_mv(float2 enc, float max_mv) {
    float2 s = enc * 2.0f - 1.0f;
    return sign(s) * (s * s) * max_mv;
}

float patch_sad_3x3(float2 uv_c, float2 uv_p, float2 step_uv) {
    float sad = 0.0f;
    [unroll]
    for (int oy = -1; oy <= 1; ++oy) {
        [unroll]
        for (int ox = -1; ox <= 1; ++ox) {
            float2 o = float2((float)ox, (float)oy) * step_uv;
            float3 dc = abs(sample_src(uv_c + o) - sample_prev(uv_p + o));
            sad += dot(dc, float3(0.30f, 0.59f, 0.11f)) + 0.15f * max(dc.r, max(dc.g, dc.b));
        }
    }
    return sad * (1.0f / 9.0f);
}

// pass_mode == 4: Coarse bidirectional optical flow (1/16 res, wide multi-ring search up to +-80px at 1080p).
float4 compute_coarse_flow(float2 uv, float2 rcp) {
    float max_mv = max(aa_info.z, 0.045f);
    float2 patch_step = rcp * 1.5f;
    float2 step_c = float2(1.0f / max(out_info.x, 1.0f), 1.0f / max(out_info.y, 1.0f));

    float best_sad = patch_sad_3x3(uv, uv, patch_step);
    float2 best_mv = float2(0.0f, 0.0f);
    float zero_sad = best_sad;
    if (zero_sad < 0.015f) {
        return float4(0.5f, 0.5f, 1.0f, zero_sad);
    }

    static const float2 ring1[8] = {
        float2( 1.0f,  0.0f), float2(-1.0f,  0.0f), float2( 0.0f,  1.0f), float2( 0.0f, -1.0f),
        float2( 1.0f,  1.0f), float2(-1.0f,  1.0f), float2( 1.0f, -1.0f), float2(-1.0f, -1.0f)
    };
    static const float radii[3] = {1.0f, 2.0f, 4.0f};
    [loop]
    for (int ri = 0; ri < 3; ++ri) {
        float rad = radii[ri];
        float bias = 0.004f * rad;
        [loop]
        for (int i = 0; i < 8; ++i) {
            float2 mv = ring1[i] * step_c * rad;
            if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
            float sad = patch_sad_3x3(uv, uv + mv, patch_step) + bias;
            if (sad < best_sad) {
                best_sad = sad;
                best_mv = mv;
            }
        }
    }
    float2 base_mv = best_mv;
    [loop]
    for (int i = 0; i < 8; ++i) {
        float2 mv = base_mv + ring1[i] * step_c * 0.5f;
        if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
        float sad = patch_sad_3x3(uv, uv + mv, patch_step) + 0.002f;
        if (sad < best_sad) {
            best_sad = sad;
            best_mv = mv;
        }
    }

    float conf = saturate(1.0f - best_sad * 2.2f);
    return float4(encode_mv(best_mv, max_mv), conf, saturate(zero_sad));
}

// pass_mode == 5: Fine optical flow refinement from coarse predictors + spatial candidates (1/8 res).
float4 compute_fine_flow(float2 uv, float2 rcp) {
    float max_mv = max(aa_info.z, 0.045f);
    float2 step_f = float2(1.0f / max(out_info.x, 1.0f), 1.0f / max(out_info.y, 1.0f));
    float2 patch_step = rcp * 1.25f;

    float zero_sad = patch_sad_3x3(uv, uv, patch_step);
    if (zero_sad < 0.013f) {
        return float4(0.5f, 0.5f, 1.0f, zero_sad);
    }

    float best_sad = zero_sad;
    float2 best_mv = float2(0.0f, 0.0f);

    static const float2 cand_offs[5] = {
        float2(0.0f, 0.0f), float2(2.0f, 0.0f), float2(-2.0f, 0.0f), float2(0.0f, 2.0f), float2(0.0f, -2.0f)
    };
    [loop]
    for (int ci = 0; ci < 5; ++ci) {
        float4 c_raw = sample_aux(uv + cand_offs[ci] * step_f);
        float2 cmv = decode_mv(c_raw.xy, max_mv);
        float penalty = (ci == 0) ? 0.001f : 0.006f;
        float sad = patch_sad_3x3(uv, uv + cmv, patch_step) + penalty;
        if (sad < best_sad) {
            best_sad = sad;
            best_mv = cmv;
        }
    }

    static const float2 dirs[8] = {
        float2( 1.0f,  0.0f), float2(-1.0f,  0.0f), float2( 0.0f,  1.0f), float2( 0.0f, -1.0f),
        float2( 1.0f,  1.0f), float2(-1.0f,  1.0f), float2( 1.0f, -1.0f), float2(-1.0f, -1.0f)
    };
    [loop]
    for (int rp = 0; rp < 2; ++rp) {
        float sc = (rp == 0) ? 0.75f : 0.25f;
        float2 base_mv = best_mv;
        [loop]
        for (int i = 0; i < 8; ++i) {
            float2 mv = base_mv + dirs[i] * step_f * sc;
            if (max(abs(mv.x), abs(mv.y)) > max_mv) continue;
            float sad = patch_sad_3x3(uv, uv + mv, patch_step) + 0.001f;
            if (sad < best_sad) {
                best_sad = sad;
                best_mv = mv;
            }
        }
    }

    float gain = saturate((zero_sad - best_sad) * 8.0f);
    float photo = saturate(1.0f - best_sad * 2.5f);
    float conf = saturate(lerp(photo * 0.5f, photo, gain));
    return float4(encode_mv(best_mv, max_mv), conf, saturate(best_sad));
}

// pass_mode == 6: Edge-aware 3x3 bilateral spatial smoothing of fine motion field.
float4 smooth_flow(float2 uv) {
    float max_mv = max(aa_info.z, 0.045f);
    float2 step_s = float2(1.0f / max(out_info.x, 1.0f), 1.0f / max(out_info.y, 1.0f));
    float4 center_raw = sample_aux(uv);
    float2 c_mv = decode_mv(center_raw.xy, max_mv);
    float c_luma = luma(sample_src(uv));

    float2 acc = c_mv * (1.2f + center_raw.z);
    float wsum = 1.2f + center_raw.z;
    float conf_acc = center_raw.z;
    float conf_w = 1.0f;

    [unroll]
    for (int oy = -1; oy <= 1; ++oy) {
        [unroll]
        for (int ox = -1; ox <= 1; ++ox) {
            if (ox == 0 && oy == 0) continue;
            float2 nuv = uv + float2((float)ox, (float)oy) * step_s;
            float4 nr = sample_aux(nuv);
            float2 nmv = decode_mv(nr.xy, max_mv);
            float nl = luma(sample_src(nuv));
            float wl = exp(-abs(nl - c_luma) * 14.0f);
            float wv = exp(-length(nmv - c_mv) * 40.0f);
            float w = wl * (0.35f + 0.65f * wv) * (0.2f + nr.z);
            acc += nmv * w;
            wsum += w;
            conf_acc += nr.z * wl;
            conf_w += wl;
        }
    }
    float2 smooth_mv = acc / max(wsum, 1e-4f);
    float smooth_conf = conf_acc / max(conf_w, 1e-4f);
    return float4(encode_mv(smooth_mv, max_mv), saturate(smooth_conf), center_raw.w);
}

// Sparse 4x3 global frame difference detects camera cuts, battle flashes, and menu transitions cheaply.
bool is_scene_cut() {
    float diff_sum = 0.0f;
    [unroll]
    for (int gy = 0; gy < 3; ++gy) {
        [unroll]
        for (int gx = 0; gx < 4; ++gx) {
            float2 guv = float2(((float)gx + 0.5f) / 4.0f, ((float)gy + 0.5f) / 3.0f);
            diff_sum += abs(luma(sample_src(guv)) - luma(sample_prev(guv)));
        }
    }
    return (diff_sum * (1.0f / 12.0f)) > 0.24f;
}

// pass_mode == 3: FSR 3.1-style disocclusion-aware bidirectional synthesis + UI safety + scene-cut gating.
float3 read_frame(float2 uv, float2 rcp) {
    float3 curr_raw = sample_src(uv);
    if (out_info.w >= 0.999f) {
        return curr_raw;
    }
    float t = saturate(out_info.w);
    float3 prev_raw = sample_prev(uv);
    int mode = (int)round(fsr_info.y);
    if (mode != 1) {
        return lerp(prev_raw, curr_raw, t);
    }

    if (is_scene_cut()) {
        return (t < 0.5f) ? prev_raw : curr_raw;
    }

    float max_mv = max(aa_info.z, 0.045f);
    float4 flow = sample_aux(uv);
    float2 mv = decode_mv(flow.xy, max_mv);
    float conf = flow.z;

    float static_diff = dot(abs(curr_raw - prev_raw), float3(0.30f, 0.59f, 0.11f));
    if (static_diff < 0.015f && max(abs(mv.x), abs(mv.y)) < (rcp.x * 1.5f)) {
        return curr_raw;
    }

    float2 uv_p = clamp(uv + mv * t, float2(0.0f, 0.0f), float2(1.0f, 1.0f));
    float2 uv_c = clamp(uv - mv * (1.0f - t), float2(0.0f, 0.0f), float2(1.0f, 1.0f));
    float3 p_w = sample_prev(uv_p);
    float3 c_w = sample_src(uv_c);

    float3 warped = lerp(p_w, c_w, t);
    float warp_err = dot(abs(p_w - c_w), float3(0.30f, 0.59f, 0.11f));

    float disocc = smoothstep(0.07f, 0.24f, warp_err);
    float trust = conf * (1.0f - disocc);
    float3 closer = (t < 0.5f) ? prev_raw : curr_raw;
    float3 out_col = lerp(closer, warped, saturate(trust));

    float3 n_min = min(min(p_w, c_w), min(prev_raw, curr_raw));
    float3 n_max = max(max(p_w, c_w), max(prev_raw, curr_raw));
    return clamp(out_col, n_min, n_max);
}

// Quality edge-search FXAA (cardinal + diagonal 3x3, second-derivative orientation, endpoint search).
float3 apply_fxaa_quality(float2 uv, float2 rcp, float rel_thresh, float sub_amt) {
    float3 cM = sample_src(uv);
    float lM = luma(cM);
    float lN = luma(sample_src(uv + float2(0.0f, -rcp.y)));
    float lS = luma(sample_src(uv + float2(0.0f,  rcp.y)));
    float lW = luma(sample_src(uv + float2(-rcp.x, 0.0f)));
    float lE = luma(sample_src(uv + float2( rcp.x, 0.0f)));

    float lMin = min(lM, min(min(lN, lS), min(lW, lE)));
    float lMax = max(lM, max(max(lN, lS), max(lW, lE)));
    float lRange = lMax - lMin;
    if (lRange < max(0.0312f, lMax * rel_thresh)) return cM;

    float lNW = luma(sample_src(uv + float2(-rcp.x, -rcp.y)));
    float lNE = luma(sample_src(uv + float2( rcp.x, -rcp.y)));
    float lSW = luma(sample_src(uv + float2(-rcp.x,  rcp.y)));
    float lSE = luma(sample_src(uv + float2( rcp.x,  rcp.y)));

    float edgeHorz = abs(lNW + lSW - 2.0f * lW) +
                     2.0f * abs(lN + lS - 2.0f * lM) +
                     abs(lNE + lSE - 2.0f * lE);
    float edgeVert = abs(lNW + lNE - 2.0f * lN) +
                     2.0f * abs(lW + lE - 2.0f * lM) +
                     abs(lSW + lSE - 2.0f * lS);
    bool isHorz = edgeHorz >= edgeVert;

    float luma1 = isHorz ? lN : lW;
    float luma2 = isHorz ? lS : lE;
    float g1 = abs(luma1 - lM);
    float g2 = abs(luma2 - lM);
    bool steep1 = g1 >= g2;
    float gradScaled = 0.25f * max(g1, g2);
    float lumaLocalAvg = 0.5f * ((steep1 ? luma1 : luma2) + lM);

    float2 normal = isHorz ? float2(0.0f, steep1 ? -rcp.y : rcp.y)
                           : float2(steep1 ? -rcp.x : rcp.x, 0.0f);
    float2 tangent = isHorz ? float2(rcp.x, 0.0f) : float2(0.0f, rcp.y);
    float2 baseUv = uv + 0.5f * normal;

    float d1 = 1.0f, d2 = 1.0f;
    float end1 = 0.0f, end2 = 0.0f;
    bool reached1 = false, reached2 = false;
    static const float steps[5] = {1.0f, 1.5f, 2.0f, 2.0f, 4.0f};
    [unroll]
    for (int i = 0; i < 5; ++i) {
        if (!reached1) {
            end1 = luma(sample_src(baseUv - tangent * d1)) - lumaLocalAvg;
            reached1 = abs(end1) >= gradScaled;
            if (!reached1) d1 += steps[i];
        }
        if (!reached2) {
            end2 = luma(sample_src(baseUv + tangent * d2)) - lumaLocalAvg;
            reached2 = abs(end2) >= gradScaled;
            if (!reached2) d2 += steps[i];
        }
    }

    bool closer1 = d1 < d2;
    float distFinal = min(d1, d2);
    float span = max(d1 + d2, 1.0f);
    bool goodSpan = ((closer1 ? end1 : end2) < 0.0f) != ((lM - lumaLocalAvg) < 0.0f);
    float edgeOffset = goodSpan ? max(0.0f, 0.5f - distFinal / span) : 0.0f;

    float avgLuma = (2.0f * (lN + lS + lW + lE) + (lNW + lNE + lSW + lSE)) * (1.0f / 12.0f);
    float subRaw = saturate(abs(avgLuma - lM) / lRange);
    float subSmooth = (-2.0f * subRaw + 3.0f) * subRaw * subRaw;
    float finalOffset = max(edgeOffset, subSmooth * subSmooth * sub_amt);
    if (finalOffset <= 1e-4f) return cM;

    return sample_src(uv + normal * finalOffset);
}

float color_delta_max(float3 a, float3 b) {
    float3 d = abs(a - b);
    return max(d.r, max(d.g, d.b));
}

// Directionally Localized Anti-Aliasing (DLAA): smooths stair-steps along long edges while keeping text stems crisp.
float3 apply_dlaa(float2 uv, float2 rcp) {
    float3 cM = sample_src(uv);
    float lM = luma(cM);
    float3 cN = sample_src(uv + float2(0.0f, -rcp.y));
    float3 cS = sample_src(uv + float2(0.0f,  rcp.y));
    float3 cW = sample_src(uv + float2(-rcp.x, 0.0f));
    float3 cE = sample_src(uv + float2( rcp.x, 0.0f));
    float lN = luma(cN), lS = luma(cS), lW = luma(cW), lE = luma(cE);
    float longH = (luma(sample_src(uv + float2(-2.0f * rcp.x, 0.0f))) + lW + lM + lE +
                   luma(sample_src(uv + float2( 2.0f * rcp.x, 0.0f)))) * 0.2f;
    float longV = (luma(sample_src(uv + float2(0.0f, -2.0f * rcp.y))) + lN + lM + lS +
                   luma(sample_src(uv + float2(0.0f,  2.0f * rcp.y)))) * 0.2f;

    float spanV = abs(lN - lS), spanH = abs(lW - lE);
    float hpV = abs(lN + lS - 2.0f * lM), hpH = abs(lW + lE - 2.0f * lM);
    bool symHSpike = (lW < lM - 0.04f && lE < lM - 0.04f) || (lW > lM + 0.04f && lE > lM + 0.04f);
    bool symVSpike = (lN < lM - 0.04f && lS < lM - 0.04f) || (lN > lM + 0.04f && lS > lM + 0.04f);
    float wV = 0.0f, wH = 0.0f;
    if (!symHSpike && (spanV > 0.05f || hpV > 0.08f)) {
        float ratioH = abs(longH - lM) / max(max(spanV, hpV * 0.5f), 1e-4f);
        wV = clamp(ratioH * 0.65f, 0.0f, 0.5f);
    }
    if (!symVSpike && (spanH > 0.05f || hpH > 0.08f)) {
        float ratioV = abs(longV - lM) / max(max(spanH, hpH * 0.5f), 1e-4f);
        wH = clamp(ratioV * 0.65f, 0.0f, 0.5f);
    }
    if (!symHSpike && !symVSpike) {
        wV = max(wV, clamp((hpV - 0.14f) * 2.0f, 0.0f, 0.25f) * saturate(1.0f - hpH * 3.0f));
        wH = max(wH, clamp((hpH - 0.14f) * 2.0f, 0.0f, 0.25f) * saturate(1.0f - hpV * 3.0f));
    }
    float wSum = wV + wH;
    if (wSum <= 1e-4f) return cM;
    bool vBright = longH > lM;
    bool hBright = longV > lM;
    float3 nbrV = ((lN > lS) == vBright) ? cN : cS;
    float3 nbrH = ((lW > lE) == hBright) ? cW : cE;
    float blend = min(0.5f, max(wV, wH));
    float3 nbr = (nbrV * wV + nbrH * wH) / wSum;
    float3 res = lerp(cM, nbr, blend);
    float3 cNW = sample_src(uv + float2(-rcp.x, -rcp.y));
    float3 cNE = sample_src(uv + float2( rcp.x, -rcp.y));
    float3 cSW = sample_src(uv + float2(-rcp.x,  rcp.y));
    float3 cSE = sample_src(uv + float2( rcp.x,  rcp.y));
    float d1 = abs(luma(cNW) - luma(cSE));
    float d2 = abs(luma(cNE) - luma(cSW));
    if (!symHSpike && !symVSpike && max(d1, d2) > 0.14f) {
        float3 dAvg = (d1 < d2) ? 0.5f * (cNW + cSE) : 0.5f * (cNE + cSW);
        float dAmt = clamp(abs(d1 - d2) * 1.15f, 0.0f, 0.22f);
        res = lerp(res, dAvg, dAmt);
    }
    return res;
}

float morph_diff(float3 a, float3 b, bool smaa) {
    return smaa ? color_delta_max(a, b) : abs(luma(a) - luma(b));
}

bool morph_has_edge(float2 uvA, float2 uvB, bool smaa, float thr) {
    float3 a = sample_src(uvA);
    float3 b = sample_src(uvB);
    float d = morph_diff(a, b, smaa);
    if (d < thr) return false;
    if (!smaa) return true;
    float2 step = uvB - uvA;
    float dPrev = color_delta_max(sample_src(uvA - step), a);
    float dNext = color_delta_max(b, sample_src(uvB + step));
    return d >= 0.45f * max(dPrev, dNext);
}

float morph_trap_area(int dIn, int span) {
    if (span <= 0) return 0.0f;
    float invSpan = 1.0f / (float)span;
    float t0 = (float)dIn * invSpan;
    float t1 = (float)(dIn + 1) * invSpan;
    if (t0 >= 0.5f) return 0.0f;
    float u0 = 0.5f - t0;
    float u1 = max(0.0f, 0.5f - t1);
    float frac = (min(t1, 0.5f) - t0) * (float)span;
    return 0.5f * (u0 + u1) * frac;
}

float morph_edge_weight(float2 uv, float2 normal, float2 tangent, bool smaa) {
    float thr = smaa ? 0.045f : 0.055f;
    int maxSteps = smaa ? 16 : 12;
    if (!morph_has_edge(uv, uv + normal, smaa, thr)) return 0.0f;

    int dl = 0;
    bool lIn = false, lOut = false;
    [loop]
    for (int il = 1; il <= 16; ++il) {
        if (il > maxSteps) break;
        float2 prev = uv - tangent * (float)(il - 1);
        float2 p = uv - tangent * (float)il;
        bool cIn = morph_has_edge(prev, p, smaa, thr);
        bool cOut = morph_has_edge(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { lIn = cIn; lOut = cOut; break; }
        dl = il;
    }
    int dr = 0;
    bool rIn = false, rOut = false;
    [loop]
    for (int ir = 1; ir <= 16; ++ir) {
        if (ir > maxSteps) break;
        float2 prev = uv + tangent * (float)(ir - 1);
        float2 p = uv + tangent * (float)ir;
        bool cIn = morph_has_edge(prev, p, smaa, thr);
        bool cOut = morph_has_edge(prev + normal, p + normal, smaa, thr);
        bool keep = morph_has_edge(p, p + normal, smaa, thr);
        if (!keep || cIn || cOut) { rIn = cIn; rOut = cOut; break; }
        dr = ir;
    }
    int span = dl + dr + 1;
    bool lOnlyIn = lIn && !lOut;
    bool lOnlyOut = !lIn && lOut;
    bool rOnlyIn = rIn && !rOut;
    bool rOnlyOut = !rIn && rOut;
    float area = 0.0f;
    if (lOnlyIn && rOnlyOut) {
        area = morph_trap_area(dl, span);
    } else if (rOnlyIn && lOnlyOut) {
        area = morph_trap_area(dr, span);
    } else if (!smaa && span >= 3 && lOnlyIn && rOnlyIn) {
        area = morph_trap_area(min(dl, dr), span) * 0.25f;
    }
    return clamp(area, 0.0f, 0.5f);
}

// Morphological AA (MLAA) or single-pass SMAA 1x (color-edge + local contrast + corner preservation).
float3 apply_morph_aa(float2 uv, float2 rcp, bool smaa) {
    float3 cM = sample_src(uv);
    float3 cN = sample_src(uv + float2(0.0f, -rcp.y));
    float3 cS = sample_src(uv + float2(0.0f,  rcp.y));
    float3 cW = sample_src(uv + float2(-rcp.x, 0.0f));
    float3 cE = sample_src(uv + float2( rcp.x, 0.0f));
    float wn = morph_edge_weight(uv, float2(0.0f, -rcp.y), float2(rcp.x, 0.0f), smaa);
    float ws = morph_edge_weight(uv, float2(0.0f,  rcp.y), float2(rcp.x, 0.0f), smaa);
    float ww = morph_edge_weight(uv, float2(-rcp.x, 0.0f), float2(0.0f, rcp.y), smaa);
    float we = morph_edge_weight(uv, float2( rcp.x, 0.0f), float2(0.0f, rcp.y), smaa);
    float sum = wn + ws + ww + we;
    if (sum <= 1e-4f) return cM;
    float scale = (sum > 0.5f) ? (0.5f / sum) : 1.0f;
    float wm = 1.0f - sum * scale;
    return cM * wm + cN * (wn * scale) + cS * (ws * scale) + cW * (ww * scale) + cE * (we * scale);
}

// Normal Filter AA (NFAA): Sobel edge-normal filter gated by diagonalness to preserve 1px H/V text stems.
float3 apply_nfaa(float2 uv, float2 rcp) {
    float3 cM = sample_src(uv);
    float lNW = luma(sample_src(uv + float2(-rcp.x, -rcp.y)));
    float lN  = luma(sample_src(uv + float2(0.0f,   -rcp.y)));
    float lNE = luma(sample_src(uv + float2( rcp.x, -rcp.y)));
    float lW  = luma(sample_src(uv + float2(-rcp.x,  0.0f)));
    float lE  = luma(sample_src(uv + float2( rcp.x,  0.0f)));
    float lSW = luma(sample_src(uv + float2(-rcp.x,  rcp.y)));
    float lS  = luma(sample_src(uv + float2(0.0f,    rcp.y)));
    float lSE = luma(sample_src(uv + float2( rcp.x,  rcp.y)));
    float gx = (lNE + 2.0f * lE + lSE) - (lNW + 2.0f * lW + lSW);
    float gy = (lSW + 2.0f * lS + lSE) - (lNW + 2.0f * lN + lNE);
    float gradLen = sqrt(gx * gx + gy * gy);
    if (gradLen < 0.24f) return cM;
    float2 n = float2(gx, gy) / gradLen;
    float diag = abs(n.x) * abs(n.y);
    if (diag < 0.05f) return cM;
    float strength = saturate((gradLen - 0.24f) * 1.4f) * saturate(diag * 2.5f);
    if (strength <= 1e-4f) return cM;
    float2 t = float2(-n.y, n.x);
    float2 stepInner = rcp * 0.45f;
    float2 stepOuter = rcp * 0.85f;
    float3 avg = (sample_src(uv + t * stepInner) +
                  sample_src(uv - t * stepInner) +
                  sample_src(uv + t * stepOuter) +
                  sample_src(uv - t * stepOuter) +
                  sample_src(uv + (n * 0.4f + t * 0.5f) * stepOuter) +
                  sample_src(uv + (n * 0.4f - t * 0.5f) * stepOuter)) * (1.0f / 6.0f);
    return lerp(cM, avg, 0.78f * strength);
}

// Conservative Morphological AA (CMAA 2.0): L/Z-shape corner smoothing preserving thin UI/text stems.
float3 apply_cmaa2(float2 uv, float2 rcp) {
    float3 cM = sample_src(uv);
    float3 cN = sample_src(uv + float2(0.0f, -rcp.y));
    float3 cS = sample_src(uv + float2(0.0f,  rcp.y));
    float3 cW = sample_src(uv + float2(-rcp.x, 0.0f));
    float3 cE = sample_src(uv + float2( rcp.x, 0.0f));
    float dN = color_delta_max(cM, cN);
    float dS = color_delta_max(cM, cS);
    float dW = color_delta_max(cM, cW);
    float dE = color_delta_max(cM, cE);
    const float thr = 0.05f;
    bool eN = dN > thr, eS = dS > thr, eW = dW > thr, eE = dE > thr;
    int cnt = (int)eN + (int)eS + (int)eW + (int)eE;
    if (cnt == 0 || cnt == 4) return cM;

    float wN = 0.0f, wS = 0.0f, wW = 0.0f, wE = 0.0f;
    bool hPair = (eN != eS);
    bool vPair = (eW != eE);
    if (hPair && vPair) {
        float3 cN2 = sample_src(uv + float2(0.0f, -2.0f * rcp.y));
        float3 cS2 = sample_src(uv + float2(0.0f,  2.0f * rcp.y));
        float3 cW2 = sample_src(uv + float2(-2.0f * rcp.x, 0.0f));
        float3 cE2 = sample_src(uv + float2( 2.0f * rcp.x, 0.0f));
        bool longN = color_delta_max(cM, cN2) > thr;
        bool longS = color_delta_max(cM, cS2) > thr;
        bool longW = color_delta_max(cM, cW2) > thr;
        bool longE = color_delta_max(cM, cE2) > thr;
        if (eN && (longW || longE)) wN = max(wN, 0.30f);
        if (eS && (longW || longE)) wS = max(wS, 0.30f);
        if (eW && (longN || longS)) wW = max(wW, 0.30f);
        if (eE && (longN || longS)) wE = max(wE, 0.30f);
        if (wN + wS + wW + wE <= 1e-4f) {
            if (eN) wN = 0.22f;
            if (eS) wS = 0.22f;
            if (eW) wW = 0.22f;
            if (eE) wE = 0.22f;
        }
    } else if (cnt == 1) {
        float3 cNW = sample_src(uv + float2(-rcp.x, -rcp.y));
        float3 cNE = sample_src(uv + float2( rcp.x, -rcp.y));
        float3 cSW = sample_src(uv + float2(-rcp.x,  rcp.y));
        float3 cSE = sample_src(uv + float2( rcp.x,  rcp.y));
        if (eN && (color_delta_max(cW, cNW) < thr || color_delta_max(cE, cNE) < thr)) wN = 0.16f;
        if (eS && (color_delta_max(cW, cSW) < thr || color_delta_max(cE, cSE) < thr)) wS = 0.16f;
        if (eW && (color_delta_max(cN, cNW) < thr || color_delta_max(cS, cSW) < thr)) wW = 0.16f;
        if (eE && (color_delta_max(cN, cNE) < thr || color_delta_max(cS, cSE) < thr)) wE = 0.16f;
    }
    float wSum = wN + wS + wW + wE;
    if (wSum <= 1e-4f) return cM;
    float sc = (wSum > 0.50f) ? (0.50f / wSum) : 1.0f;
    return cM * (1.0f - wSum * sc) + cN * (wN * sc) + cS * (wS * sc) + cW * (wW * sc) + cE * (wE * sc);
}

// pass_mode == 7: Second refinement pass for SMAA 2x Ultra (smooths residual staircase steps along tangent).
float3 apply_smaa_refine(float2 uv, float2 rcp) {
    float3 cM = sample_src(uv);
    float lNW = luma(sample_src(uv + float2(-rcp.x, -rcp.y)));
    float lN  = luma(sample_src(uv + float2(0.0f,   -rcp.y)));
    float lNE = luma(sample_src(uv + float2( rcp.x, -rcp.y)));
    float lW  = luma(sample_src(uv + float2(-rcp.x,  0.0f)));
    float lM  = luma(cM);
    float lE  = luma(sample_src(uv + float2( rcp.x,  0.0f)));
    float lSW = luma(sample_src(uv + float2(-rcp.x,  rcp.y)));
    float lS  = luma(sample_src(uv + float2(0.0f,    rcp.y)));
    float lSE = luma(sample_src(uv + float2( rcp.x,  rcp.y)));
    float gx = (lNE + 2.0f * lE + lSE) - (lNW + 2.0f * lW + lSW);
    float gy = (lSW + 2.0f * lS + lSE) - (lNW + 2.0f * lN + lNE);
    float gLen = sqrt(gx * gx + gy * gy);
    if (gLen < 0.16f) return cM;
    float2 n = float2(gx, gy) / gLen;
    float diag = abs(n.x) * abs(n.y);
    if (diag < 0.08f) return cM;
    float2 t = float2(-n.y, n.x);
    float3 p1 = sample_src(uv + t * rcp * 0.75f);
    float3 p2 = sample_src(uv - t * rcp * 0.75f);
    float3 p3 = sample_src(uv + t * rcp * 1.45f);
    float3 p4 = sample_src(uv - t * rcp * 1.45f);
    float3 smooth_t = (p1 + p2) * 0.35f + (p3 + p4) * 0.15f;
    float amt = saturate((gLen - 0.16f) * 1.2f) * saturate(diag * 3.0f) * 0.62f;
    float mnL = min(lM, min(min(lN, lS), min(lW, lE)));
    float mxL = max(lM, max(max(lN, lS), max(lW, lE)));
    float3 mixed = lerp(cM, smooth_t, amt);
    return clamp(mixed, float3(min(cM.r, mnL), min(cM.g, mnL), min(cM.b, mnL)),
                 float3(max(cM.r, mxL), max(cM.g, mxL), max(cM.b, mxL)));
}

void easu_set(inout float2 dir, inout float len, float w, float la, float lb, float lc, float ld, float le) {
    float dc = ld - lc;
    float cb = lc - lb;
    float maxX = max(abs(dc), abs(cb));
    float dx = ld - lb;
    float lx = maxX > 1e-5f ? saturate(abs(dx) / maxX) : 0.0f;
    dir.x += dx * w;

    float ec = le - lc;
    float ca = lc - la;
    float maxY = max(abs(ec), abs(ca));
    float dy = le - la;
    float ly = maxY > 1e-5f ? saturate(abs(dy) / maxY) : 0.0f;
    dir.y += dy * w;

    len += (lx * lx + ly * ly) * 0.5f * w;
}

void easu_tap(inout float3 accum, inout float aw, float2 off, float2 dir, float2 len2, float lob, float clp, float3 px) {
    float rx = off.x * dir.x + off.y * dir.y;
    float ry = off.x * (-dir.y) + off.y * dir.x;
    float2 s = float2(rx * len2.x, ry * len2.y);
    float d2 = min(dot(s, s), clp);
    float wB = 0.4f * d2 - 1.0f;
    float wA = lob * d2 - 1.0f;
    float w = (1.5625f * wB * wB - 0.5625f) * (wA * wA);
    accum += px * w;
    aw += w;
}

float3 fetch_texel(float2 coord, float2 src_size, float2 src_rcp) {
    float2 c = clamp(coord, float2(0.0f, 0.0f), src_size - 1.0f);
    return sample_src((c + 0.5f) * src_rcp);
}

// True 12-tap AMD FidelityFX FSR 1.0 EASU (anisotropic edge-aligned Lanczos2).
float3 apply_easu(float2 uv, float2 src_size, float2 src_rcp) {
    float2 pp = uv * src_size - 0.5f;
    float2 fp = floor(pp);
    float2 f = pp - fp;

    float3 pb = fetch_texel(fp + float2( 0.0f, -1.0f), src_size, src_rcp);
    float3 pc = fetch_texel(fp + float2( 1.0f, -1.0f), src_size, src_rcp);
    float3 pe = fetch_texel(fp + float2(-1.0f,  0.0f), src_size, src_rcp);
    float3 pf = fetch_texel(fp + float2( 0.0f,  0.0f), src_size, src_rcp);
    float3 pg = fetch_texel(fp + float2( 1.0f,  0.0f), src_size, src_rcp);
    float3 ph = fetch_texel(fp + float2( 2.0f,  0.0f), src_size, src_rcp);
    float3 pi = fetch_texel(fp + float2(-1.0f,  1.0f), src_size, src_rcp);
    float3 pj = fetch_texel(fp + float2( 0.0f,  1.0f), src_size, src_rcp);
    float3 pk = fetch_texel(fp + float2( 1.0f,  1.0f), src_size, src_rcp);
    float3 pl = fetch_texel(fp + float2( 2.0f,  1.0f), src_size, src_rcp);
    float3 pn = fetch_texel(fp + float2( 0.0f,  2.0f), src_size, src_rcp);
    float3 po = fetch_texel(fp + float2( 1.0f,  2.0f), src_size, src_rcp);

    float2 dir = float2(0.0f, 0.0f);
    float len = 0.0f;
    easu_set(dir, len, (1.0f - f.x) * (1.0f - f.y), luma(pb), luma(pe), luma(pf), luma(pg), luma(pj));
    easu_set(dir, len, f.x * (1.0f - f.y), luma(pc), luma(pf), luma(pg), luma(ph), luma(pk));
    easu_set(dir, len, (1.0f - f.x) * f.y, luma(pf), luma(pi), luma(pj), luma(pk), luma(pn));
    easu_set(dir, len, f.x * f.y, luma(pg), luma(pj), luma(pk), luma(pl), luma(po));

    float dirSq = dot(dir, dir);
    if (dirSq < (1.0f / 32768.0f)) {
        dir = float2(1.0f, 0.0f);
        len = 0.0f;
    } else {
        dir *= rsqrt(dirSq);
    }
    len = saturate(len);
    float stretch = dot(dir, dir) / max(abs(dir.x), abs(dir.y));
    float2 len2 = float2(1.0f + (stretch - 1.0f) * len, 1.0f - 0.5f * len);
    float lob = 0.5f - 0.25f * len;
    float clp = 1.0f / lob;

    float3 accum = float3(0.0f, 0.0f, 0.0f);
    float aw = 0.0f;
    easu_tap(accum, aw, float2( 0.0f, -1.0f) - f, dir, len2, lob, clp, pb);
    easu_tap(accum, aw, float2( 1.0f, -1.0f) - f, dir, len2, lob, clp, pc);
    easu_tap(accum, aw, float2(-1.0f,  0.0f) - f, dir, len2, lob, clp, pe);
    easu_tap(accum, aw, float2( 0.0f,  0.0f) - f, dir, len2, lob, clp, pf);
    easu_tap(accum, aw, float2( 1.0f,  0.0f) - f, dir, len2, lob, clp, pg);
    easu_tap(accum, aw, float2( 2.0f,  0.0f) - f, dir, len2, lob, clp, ph);
    easu_tap(accum, aw, float2(-1.0f,  1.0f) - f, dir, len2, lob, clp, pi);
    easu_tap(accum, aw, float2( 0.0f,  1.0f) - f, dir, len2, lob, clp, pj);
    easu_tap(accum, aw, float2( 1.0f,  1.0f) - f, dir, len2, lob, clp, pk);
    easu_tap(accum, aw, float2( 2.0f,  1.0f) - f, dir, len2, lob, clp, pl);
    easu_tap(accum, aw, float2( 0.0f,  2.0f) - f, dir, len2, lob, clp, pn);
    easu_tap(accum, aw, float2( 1.0f,  2.0f) - f, dir, len2, lob, clp, po);

    float3 mn4 = min(min(pf, pg), min(pj, pk));
    float3 mx4 = max(max(pf, pg), max(pj, pk));
    return clamp(accum / max(aw, 1e-4f), mn4, mx4);
}

// 4-tap rotated-grid supersampled downsample for crisp high-internal-res antialiasing.
float3 apply_downsample_rgss(float2 uv, float2 src_size, float2 dst_size, float2 src_rcp) {
    float2 step_uv = (src_size / max(dst_size, float2(1.0f, 1.0f))) * src_rcp;
    float3 c0 = sample_src(uv + float2( 0.125f,  0.375f) * step_uv);
    float3 c1 = sample_src(uv + float2(-0.125f, -0.375f) * step_uv);
    float3 c2 = sample_src(uv + float2( 0.375f, -0.125f) * step_uv);
    float3 c3 = sample_src(uv + float2(-0.375f,  0.125f) * step_uv);
    return (c0 + c1 + c2 + c3) * 0.25f;
}

// True AMD FidelityFX FSR 1.0 RCAS in output pixel space (per-channel safe negative lobe).
float3 apply_rcas(float2 uv, float2 rcp, float sharp) {
    float3 e = sample_src(uv);
    float3 n = sample_src(uv + float2(0.0f, -rcp.y));
    float3 s = sample_src(uv + float2(0.0f,  rcp.y));
    float3 w = sample_src(uv + float2(-rcp.x, 0.0f));
    float3 ea = sample_src(uv + float2( rcp.x, 0.0f));

    float3 mn = min(e, min(min(n, s), min(w, ea)));
    float3 mx = max(e, max(max(n, s), max(w, ea)));
    float3 hitMin = mn / max(4.0f * mx, float3(1e-5f, 1e-5f, 1e-5f));
    float3 hitMax = (1.0f - mx) / max(4.0f * (1.0f - mn), float3(1e-5f, 1e-5f, 1e-5f));
    float3 limitRGB = min(hitMin, hitMax);
    float safeLobe = min(limitRGB.r, min(limitRGB.g, limitRGB.b));
    float peak = lerp(0.015f, 0.1875f, saturate(sharp));
    float lobe = -min(max(safeLobe, 0.0f), peak);
    float rcpL = 1.0f / (1.0f + 4.0f * lobe);
    return saturate((e + lobe * (n + s + w + ea)) * rcpL);
}

float4 PSMain(PSIn input) : SV_Target {
    int preset = (int)round(out_info.z);
    int filt = (int)round(fsr_info.x);
    int pass_mode = (int)round(fsr_info.z);
    float2 rcp = src_info.xy;

    if (pass_mode == 4) {
        return compute_coarse_flow(input.uv, rcp);
    }
    if (pass_mode == 5) {
        return compute_fine_flow(input.uv, rcp);
    }
    if (pass_mode == 6) {
        return smooth_flow(input.uv);
    }
    if (pass_mode == 3) {
        return float4(read_frame(input.uv, rcp), 1.0f);
    }

    if (pass_mode == 7) {
        float ref_stride = clamp(aa_info.x * 0.45f, 1.0f, 1.8f);
        return float4(apply_smaa_refine(input.uv, rcp * ref_stride), 1.0f);
    }

    if (pass_mode == 0) {
        int aa_mode = (int)round(fsr_info.y);
        float aa_stride = clamp(aa_info.x * 0.5f, 1.0f, 2.0f);
        float2 aa_rcp = rcp * aa_stride;
        if (aa_mode <= 0) {
            return float4(sample_src(input.uv), 1.0f);
        } else if (aa_mode == 2) {
            return float4(apply_dlaa(input.uv, aa_rcp), 1.0f);
        } else if (aa_mode == 3) {
            return float4(apply_morph_aa(input.uv, aa_rcp, false), 1.0f);
        } else if (aa_mode == 4 || aa_mode == 7) {
            return float4(apply_morph_aa(input.uv, aa_rcp, true), 1.0f);
        } else if (aa_mode == 5) {
            return float4(apply_nfaa(input.uv, aa_rcp), 1.0f);
        } else if (aa_mode == 6) {
            return float4(apply_cmaa2(input.uv, aa_rcp), 1.0f);
        } else {
            float fxaa_stride = clamp(aa_info.x * 0.375f, 1.0f, 1.5f);
            float rel_thresh = (filt == 4) ? 0.0625f : 0.095f;
            float sub_amt = (filt == 4) ? 0.58f : (preset == 1 && filt < 2 ? 0.58f : 0.42f);
            return float4(apply_fxaa_quality(input.uv, rcp * fxaa_stride, rel_thresh, sub_amt), 1.0f);
        }
    }

    if (pass_mode == 1) {
        bool down = (out_info.x < src_info.z - 0.5f) || (out_info.y < src_info.w - 0.5f);
        bool same = (abs(out_info.x - src_info.z) <= 0.5f) && (abs(out_info.y - src_info.w) <= 0.5f);
        float3 up_col;
        if (same) {
            up_col = sample_src(input.uv);
        } else if (down) {
            up_col = apply_downsample_rgss(input.uv, src_info.zw, out_info.xy, rcp);
        } else if (filt >= 2) {
            up_col = apply_easu(input.uv, src_info.zw, rcp);
        } else {
            up_col = sample_src(input.uv);
        }
        return float4(up_col, 1.0f);
    }

    float3 col;
    float rcas_sharp = (aa_info.y > 0.5f) ? (fsr_info.w * 0.25f) : fsr_info.w;
    if (filt == 0) {
        float2 snap = (floor(input.uv * src_info.zw) + 0.5f) * rcp;
        col = sample_src(snap);
    } else if (filt >= 2) {
        col = apply_rcas(input.uv, rcp, rcas_sharp);
    } else if (out_info.x < src_info.z - 0.5f || out_info.y < src_info.w - 0.5f) {
        col = apply_downsample_rgss(input.uv, src_info.zw, out_info.xy, rcp);
    } else {
        col = sample_src(input.uv);
    }

    if (preset == 0 || preset == 1) {
        return float4(col, 1.0f);
    }

    if (preset == 2) { // Persona Vibrance (micro-contrast only when RCAS is off)
        if (filt < 2) {
            col = apply_rcas(input.uv, rcp, 0.25f);
        }
        float maxC = max(col.r, max(col.g, col.b));
        float minC = min(col.r, min(col.g, col.b));
        float sat = maxC - minC;
        float lm = luma(col);
        col = saturate(lerp(float3(lm, lm, lm), col, 1.0f + (1.0f - sat) * 0.26f));
        col = saturate(col * (col * (col * 0.14f + 0.88f) - 0.02f) * 1.03f);
    } else if (preset == 3) { // PSP LCD / CRT Scanlines
        float scan = sin(input.uv.y * 272.0f * 3.14159265f * 2.0f);
        float grille = sin(input.uv.x * out_info.x * 1.15f);
        float mask = 0.90f + 0.10f * scan;
        float sub = 0.96f + 0.04f * grille;
        float3 bloom = 0.25f * (sample_src(input.uv + float2(rcp.x * 1.5f, 0.0f)) +
                                sample_src(input.uv - float2(rcp.x * 1.5f, 0.0f)) +
                                sample_src(input.uv + float2(0.0f, rcp.y * 1.5f)) +
                                sample_src(input.uv - float2(0.0f, rcp.y * 1.5f)));
        col = saturate((col * 1.06f + max(bloom - 0.55f, 0.0f) * 0.25f) * mask * sub);
    } else if (preset == 4) { // Crisp Bloom + Sharpen
        float3 b0 = sample_src(input.uv + float2( rcp.x * 2.5f,  rcp.y * 2.5f));
        float3 b1 = sample_src(input.uv + float2(-rcp.x * 2.5f,  rcp.y * 2.5f));
        float3 b2 = sample_src(input.uv + float2( rcp.x * 2.5f, -rcp.y * 2.5f));
        float3 b3 = sample_src(input.uv + float2(-rcp.x * 2.5f, -rcp.y * 2.5f));
        float3 glow = max((b0 + b1 + b2 + b3) * 0.25f - 0.62f, 0.0f);
        float3 base = filt < 2 ? apply_rcas(input.uv, rcp, 0.35f) : col;
        col = saturate(base + glow * 0.45f);
    } else if (preset == 5) { // Cel Ink Outline
        float n = luma(sample_src(input.uv + float2(0.0f, -rcp.y)));
        float s = luma(sample_src(input.uv + float2(0.0f,  rcp.y)));
        float e = luma(sample_src(input.uv + float2( rcp.x, 0.0f)));
        float w = luma(sample_src(input.uv + float2(-rcp.x, 0.0f)));
        float edge = saturate((abs(n - s) + abs(e - w)) * 2.2f - 0.16f);
        edge = min(edge, 0.72f);
        float lm = luma(col);
        col = saturate(lerp(float3(lm, lm, lm), col, 1.18f) * (1.0f - edge * 0.75f));
    } else if (preset == 6) { // PSP Handheld LCD
        float gy = 0.93f + 0.07f * sin(input.uv.y * 272.0f * 6.283185f);
        float gx = 0.94f + 0.06f * sin(input.uv.x * 480.0f * 6.283185f);
        col = saturate(pow(max(col, float3(0.0f, 0.0f, 0.0f)), float3(0.95f, 0.95f, 0.95f)) * 1.08f * gx * gy);
    } else if (preset == 7) { // Warm Retro Film
        float2 d = input.uv - 0.5f;
        float vig = clamp(1.0f - dot(d, d) * 0.45f, 0.65f, 1.0f);
        float3 warm = float3(col.r * 1.06f + 0.015f, col.g * 1.01f, col.b * 0.93f);
        col = saturate(warm * vig);
    } else if (preset == 8) { // CAS Adaptive Sharpen
        col = apply_rcas(input.uv, rcp, 0.65f);
    }

    return float4(col, 1.0f);
}
)";

constexpr const char *kUiShaderHlsl = R"(
struct VSIn {
    float2 pos : POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

Texture2D ui_tex : register(t0);
SamplerState ui_samp : register(s0);

PSIn VSMain(VSIn input) {
    PSIn o;
    o.pos = float4(input.pos, 0.0f, 1.0f);
    o.uv  = input.uv;
    o.col = input.col;
    return o;
}

float4 PSMain(PSIn input) : SV_Target {
    if (input.uv.x < 0.0f) {
        return input.col;
    }
    float mask = ui_tex.Sample(ui_samp, input.uv).r;
    return float4(input.col.rgb, input.col.a * mask);
}
)";

struct GeVertex {
    float x, y, z, w;
    float u, v;
    std::uint32_t col;
};

struct PostVertex {
    float x, y, u, v;
};

struct UiVertex {
    float x, y, u, v;
    std::uint32_t col;
};

struct GeConstants {
    std::uint32_t flags0[4]{};
    std::uint32_t flags1[4]{};
    float tex_xform[4]{1.0f, 1.0f, 0.0f, 0.0f};
    std::uint32_t flags2[4]{};
};

struct PostConstants {
    float src_info[4]{};
    float out_info[4]{};
    float fsr_info[4]{};
    float aa_info[4]{};
};

struct CachedGpuTexture {
    ID3D11Texture2D *tex{};
    ID3D11ShaderResourceView *srv{};
    int orig_w{};
    int orig_h{};
    int gpu_w{};
    int gpu_h{};
    std::uint64_t pack_id{};
    std::uint64_t last_used{};
};

struct GpuRenderTarget {
    ID3D11Texture2D *color{};
    ID3D11RenderTargetView *rtv{};
    ID3D11ShaderResourceView *srv{};
    ID3D11Texture2D *depth{};
    ID3D11DepthStencilView *dsv{};
    int w{};
    int h{};
    bool drawn_this_frame{false};
    std::uint64_t last_used{};
};

void safe_release(IUnknown *obj) {
    if (obj != nullptr) obj->Release();
}

std::array<float, 16> mul_mat4(const std::array<float, 16> &a, const std::array<float, 16> &b) {
    std::array<float, 16> out{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[static_cast<std::size_t>(k) * 4u + row] * b[static_cast<std::size_t>(col) * 4u + k];
            }
            out[static_cast<std::size_t>(col) * 4u + row] = sum;
        }
    }
    return out;
}

std::array<float, 4> mul_mat4_vec4(const std::array<float, 16> &m, const std::array<float, 4> &v) {
    std::array<float, 4> out{};
    for (int row = 0; row < 4; ++row) {
        out[row] = m[row] * v[0] + m[4 + row] * v[1] + m[8 + row] * v[2] + m[12 + row] * v[3];
    }
    return out;
}

D3D11_COMPARISON_FUNC map_depth_func(std::uint32_t fn) noexcept {
    switch (fn) {
    case 0u: return D3D11_COMPARISON_NEVER;
    case 1u: return D3D11_COMPARISON_ALWAYS;
    case 2u: return D3D11_COMPARISON_EQUAL;
    case 3u: return D3D11_COMPARISON_NOT_EQUAL;
    case 4u: return D3D11_COMPARISON_LESS;
    case 5u: return D3D11_COMPARISON_LESS_EQUAL;
    case 6u: return D3D11_COMPARISON_GREATER;
    case 7u: return D3D11_COMPARISON_GREATER_EQUAL;
    default: return D3D11_COMPARISON_GREATER_EQUAL;
    }
}

D3D11_BLEND map_blend_factor(std::uint32_t factor, bool is_src) noexcept {
    switch (factor) {
    case 0u: return is_src ? D3D11_BLEND_DEST_COLOR : D3D11_BLEND_SRC_COLOR;
    case 1u: return is_src ? D3D11_BLEND_INV_DEST_COLOR : D3D11_BLEND_INV_SRC_COLOR;
    case 2u: return D3D11_BLEND_SRC_ALPHA;
    case 3u: return D3D11_BLEND_INV_SRC_ALPHA;
    case 4u: return D3D11_BLEND_DEST_ALPHA;
    case 5u: return D3D11_BLEND_INV_DEST_ALPHA;
    case 6u:
    case 8u: return D3D11_BLEND_ONE;
    case 7u:
    case 9u: return D3D11_BLEND_ZERO;
    case 10u: return D3D11_BLEND_BLEND_FACTOR;
    default: return is_src ? D3D11_BLEND_ONE : D3D11_BLEND_ZERO;
    }
}

D3D11_BLEND_OP map_blend_op(std::uint32_t eq) noexcept {
    switch (eq) {
    case 1u: return D3D11_BLEND_OP_SUBTRACT;
    case 2u: return D3D11_BLEND_OP_REV_SUBTRACT;
    case 3u: return D3D11_BLEND_OP_MIN;
    case 4u: return D3D11_BLEND_OP_MAX;
    case 0u:
    default: return D3D11_BLEND_OP_ADD;
    }
}

#endif

} // namespace

struct D3D11GpuBackend::Impl {
#if defined(_WIN32)
    SDL_Window *window{};
    HWND hwnd{};
    ID3D11Device *dev{};
    ID3D11DeviceContext *ctx{};
    IDXGISwapChain *swapchain{};
    ID3D11RenderTargetView *backbuffer_rtv{};

    ID3D11VertexShader *ge_vs{};
    ID3D11PixelShader *ge_ps{};
    ID3D11InputLayout *ge_il{};
    ID3D11Buffer *ge_vb{};
    ID3D11Buffer *ge_cb{};

    ID3D11VertexShader *post_vs{};
    ID3D11PixelShader *post_ps{};
    ID3D11InputLayout *post_il{};
    ID3D11Buffer *post_vb{};
    ID3D11Buffer *post_cb{};

    ID3D11VertexShader *ui_vs{};
    ID3D11PixelShader *ui_ps{};
    ID3D11InputLayout *ui_il{};
    ID3D11Buffer *ui_vb{};

    ID3D11SamplerState *samp_nearest_wrap{};
    ID3D11SamplerState *samp_nearest_clamp{};
    ID3D11SamplerState *samp_linear_wrap{};
    ID3D11SamplerState *samp_linear_clamp{};

    ID3D11RasterizerState *rast_none{};
    ID3D11RasterizerState *rast_cw{};
    ID3D11RasterizerState *rast_ccw{};
    ID3D11BlendState *blend_ui{};

    ID3D11Texture2D *font_tex{};
    ID3D11ShaderResourceView *font_srv{};

    // Fallback EDRAM CPU upload texture + immutable curr/prev snapshots for GPU Frame Gen & display ticks.
    ID3D11Texture2D *edram_tex{};
    ID3D11ShaderResourceView *edram_srv{};
    ID3D11Texture2D *curr_scene_tex{};
    ID3D11ShaderResourceView *curr_scene_srv{};
    int curr_scene_w{};
    int curr_scene_h{};
    ID3D11Texture2D *prev_scene_tex{};
    ID3D11ShaderResourceView *prev_scene_srv{};
    int prev_scene_w{};
    int prev_scene_h{};
    ID3D11Texture2D *flow_coarse_tex{};
    ID3D11RenderTargetView *flow_coarse_rtv{};
    ID3D11ShaderResourceView *flow_coarse_srv{};
    int flow_coarse_w{};
    int flow_coarse_h{};
    ID3D11Texture2D *flow_raw_tex{};
    ID3D11RenderTargetView *flow_raw_rtv{};
    ID3D11ShaderResourceView *flow_raw_srv{};
    int flow_raw_w{};
    int flow_raw_h{};
    ID3D11Texture2D *flow_tex{};
    ID3D11RenderTargetView *flow_rtv{};
    ID3D11ShaderResourceView *flow_srv{};
    int flow_w{};
    int flow_h{};
    bool flow_dirty{true};
    ID3D11Texture2D *fg_tex{};
    ID3D11RenderTargetView *fg_rtv{};
    ID3D11ShaderResourceView *fg_srv{};
    int fg_w{};
    int fg_h{};
    ID3D11Texture2D *aa_tex{};
    ID3D11RenderTargetView *aa_rtv{};
    ID3D11ShaderResourceView *aa_srv{};
    int aa_w{};
    int aa_h{};
    ID3D11Texture2D *aa2_tex{};
    ID3D11RenderTargetView *aa2_rtv{};
    ID3D11ShaderResourceView *aa2_srv{};
    int aa2_w{};
    int aa2_h{};
    ID3D11Texture2D *upscale_tex{};
    ID3D11RenderTargetView *upscale_rtv{};
    ID3D11ShaderResourceView *upscale_srv{};
    int upscale_w{};
    int upscale_h{};

    bool ensure_post_target(ID3D11Texture2D *&tex, ID3D11RenderTargetView *&rtv, ID3D11ShaderResourceView *&srv,
        int &cur_w, int &cur_h, int req_w, int req_h) {
        if (tex != nullptr && rtv != nullptr && srv != nullptr && cur_w == req_w && cur_h == req_h) return true;
        safe_release(srv); srv = nullptr;
        safe_release(rtv); rtv = nullptr;
        safe_release(tex); tex = nullptr;
        cur_w = 0;
        cur_h = 0;
        if (req_w <= 0 || req_h <= 0) return false;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(req_w);
        desc.Height = static_cast<UINT>(req_h);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&desc, nullptr, &tex)) ||
            FAILED(dev->CreateRenderTargetView(tex, nullptr, &rtv)) ||
            FAILED(dev->CreateShaderResourceView(tex, nullptr, &srv))) {
            safe_release(srv); srv = nullptr;
            safe_release(rtv); rtv = nullptr;
            safe_release(tex); tex = nullptr;
            return false;
        }
        cur_w = req_w;
        cur_h = req_h;
        return true;
    }

    ID3D11ShaderResourceView *active_scene_srv{};
    int active_scene_w{static_cast<int>(kNativeW)};
    int active_scene_h{static_cast<int>(kNativeH)};
    bool have_prev_scene{false};

    std::unordered_map<std::uint64_t, ID3D11DepthStencilState *> ds_cache;
    std::unordered_map<std::uint64_t, ID3D11BlendState *> blend_cache;
    std::unordered_map<std::uint64_t, CachedGpuTexture> textures;
    std::unordered_map<std::uint32_t, CachedGpuTexture> dynamic_textures;
    std::unordered_map<std::uint32_t, std::pair<std::uint64_t, int>> tex_churn;
    std::unordered_map<std::uint32_t, GpuRenderTarget> targets;

    std::vector<GeVertex> ge_verts;
    std::vector<UiVertex> ui_verts;
    std::vector<std::uint32_t> xbrz_scratch;
    float ui_logical_w{450.0f};
    float ui_logical_h{276.0f};
    std::uint64_t draw_serial{};

    bool init_swapchain_rtv(int w, int h) {
        safe_release(backbuffer_rtv);
        backbuffer_rtv = nullptr;
        if (w <= 0 || h <= 0) return false;
        HRESULT hr = swapchain->ResizeBuffers(0, static_cast<UINT>(w), static_cast<UINT>(h), DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr)) return false;
        ID3D11Texture2D *bb = nullptr;
        hr = swapchain->GetBuffer(0, IID_ID3D11Texture2D, reinterpret_cast<void **>(&bb));
        if (FAILED(hr) || bb == nullptr) return false;
        hr = dev->CreateRenderTargetView(bb, nullptr, &backbuffer_rtv);
        bb->Release();
        return SUCCEEDED(hr);
    }

    ID3D11DepthStencilState *get_depth_state(const DepthState &ds, bool clear_mode, std::uint32_t clear_flags) {
        const bool test = !clear_mode && ds.test_enabled;
        const bool write = clear_mode ? ((clear_flags & 4u) != 0u) : ds.write_enabled;
        const std::uint32_t fn = clear_mode ? 1u : ds.function;
        const std::uint64_t key = (static_cast<std::uint64_t>(test ? 1u : 0u)) |
                                  (static_cast<std::uint64_t>(write ? 1u : 0u) << 1u) |
                                  (static_cast<std::uint64_t>(fn & 7u) << 2u);
        auto it = ds_cache.find(key);
        if (it != ds_cache.end()) return it->second;

        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = (test || write) ? TRUE : FALSE;
        desc.DepthWriteMask = write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = test ? map_depth_func(fn) : D3D11_COMPARISON_ALWAYS;
        ID3D11DepthStencilState *state = nullptr;
        dev->CreateDepthStencilState(&desc, &state);
        ds_cache.emplace(key, state);
        return state;
    }

    ID3D11BlendState *get_blend_state(const BlendState &bs, bool clear_mode) {
        const bool enabled = !clear_mode && bs.enabled;
        const std::uint64_t key = enabled
            ? (1ull | (static_cast<std::uint64_t>(bs.source_factor) << 1u) |
               (static_cast<std::uint64_t>(bs.destination_factor) << 8u) |
               (static_cast<std::uint64_t>(bs.equation) << 16u))
            : 0ull;
        auto it = blend_cache.find(key);
        if (it != blend_cache.end()) return it->second;

        D3D11_BLEND_DESC desc{};
        desc.RenderTarget[0].BlendEnable = enabled ? TRUE : FALSE;
        desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (enabled) {
            const HostBlend host = host_blend(bs);
            desc.RenderTarget[0].SrcBlend = map_blend_factor(host.source_factor, true);
            desc.RenderTarget[0].DestBlend = map_blend_factor(host.destination_factor, false);
            desc.RenderTarget[0].BlendOp = map_blend_op(bs.equation);
            desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
            desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
            desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        }
        ID3D11BlendState *state = nullptr;
        dev->CreateBlendState(&desc, &state);
        blend_cache.emplace(key, state);
        return state;
    }

    void destroy_targets() {
        for (auto &[addr, rt] : targets) {
            (void)addr;
            safe_release(rt.color);
            safe_release(rt.rtv);
            safe_release(rt.srv);
            safe_release(rt.depth);
            safe_release(rt.dsv);
        }
        targets.clear();
        active_scene_srv = nullptr;
        have_prev_scene = false;
    }

    void destroy_textures() {
        for (auto &[k, t] : textures) {
            (void)k;
            safe_release(t.tex);
            safe_release(t.srv);
        }
        textures.clear();
        for (auto &[a, t] : dynamic_textures) {
            (void)a;
            safe_release(t.tex);
            safe_release(t.srv);
        }
        dynamic_textures.clear();
        tex_churn.clear();
    }

    GpuRenderTarget *get_or_create_target(std::uint32_t addr, int scale) {
        const std::uint32_t norm = addr & 0x1FFFFFFFu;
        const int req_w = static_cast<int>(kNativeW) * std::clamp(scale, 1, 4);
        const int req_h = static_cast<int>(kNativeH) * std::clamp(scale, 1, 4);
        auto &rt = targets[norm];
        if (rt.color != nullptr && rt.w == req_w && rt.h == req_h) {
            return &rt;
        }
        safe_release(rt.color);
        safe_release(rt.rtv);
        safe_release(rt.srv);
        safe_release(rt.depth);
        safe_release(rt.dsv);
        rt = GpuRenderTarget{};

        D3D11_TEXTURE2D_DESC cdesc{};
        cdesc.Width = static_cast<UINT>(req_w);
        cdesc.Height = static_cast<UINT>(req_h);
        cdesc.MipLevels = 1;
        cdesc.ArraySize = 1;
        cdesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        cdesc.SampleDesc.Count = 1;
        cdesc.Usage = D3D11_USAGE_DEFAULT;
        cdesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&cdesc, nullptr, &rt.color))) return nullptr;
        if (FAILED(dev->CreateRenderTargetView(rt.color, nullptr, &rt.rtv))) return nullptr;
        if (FAILED(dev->CreateShaderResourceView(rt.color, nullptr, &rt.srv))) return nullptr;

        D3D11_TEXTURE2D_DESC ddesc = cdesc;
        ddesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        ddesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(dev->CreateTexture2D(&ddesc, nullptr, &rt.depth))) return nullptr;
        if (FAILED(dev->CreateDepthStencilView(rt.depth, nullptr, &rt.dsv))) return nullptr;

        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        ctx->ClearRenderTargetView(rt.rtv, black);
        ctx->ClearDepthStencilView(rt.dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
        rt.w = req_w;
        rt.h = req_h;
        return &rt;
    }

    const CachedGpuTexture *fetch_texture(const psprecomp::GuestMemory &memory, const TextureState &tex,
        TexturePackManager &pack, const HwGpuSettings &cfg) {
        if (!tex.enabled || tex.width == 0u || tex.height == 0u || tex.address == 0u) return nullptr;
        const std::uint64_t base_key = texture_key(memory, tex);

        thread_local std::vector<std::uint32_t> raw_rgba;
        const std::uint32_t norm_addr = tex.address & 0x1FFFFFFFu;
        auto &churn_entry = tex_churn[norm_addr];
        if (churn_entry.first != base_key) {
            churn_entry.first = base_key;
            if (churn_entry.second < 10) ++churn_entry.second;
        }
        const bool is_video = tex.width >= 480u && tex.height >= 240u && tex.format == TextureFormat::Rgba8888;
        const bool is_render_target = targets.contains(norm_addr);
        const HdTextureImage *hd_img = nullptr;
        std::uint64_t pack_id = 0u;
        if (!is_video && !is_render_target && cfg.hd_textures && pack.has_entries()) {
            hd_img = pack.lookup_or_queue(memory, tex, pack_id, base_key);
        }

        const bool is_video_or_dynamic = hd_img == nullptr && (is_video || churn_entry.second >= 2);
        const bool eligible_2d = !is_video_or_dynamic && hd_img == nullptr && !is_render_target && tex.width <= 512u && tex.height <= 512u;
        const int active_xbrz = active_texture_scaler(cfg.xbrz_scale, eligible_2d);
        const std::uint64_t cache_key = base_key ^ (static_cast<std::uint64_t>(active_xbrz) << 58u) ^
                                        (static_cast<std::uint64_t>(cfg.prompt_style) << 54u) ^
                                        (pack_id * 0x9E3779B97F4A7C15ull);
        ++draw_serial;

        if (is_video_or_dynamic) {
            auto dit = dynamic_textures.find(norm_addr);
            if (dit != dynamic_textures.end() && dit->second.pack_id == base_key &&
                dit->second.orig_w == tex.width && dit->second.orig_h == tex.height) {
                dit->second.last_used = draw_serial;
                return &dit->second;
            }
            if (!decode_texture(memory, tex, raw_rgba) || raw_rgba.empty()) return nullptr;
            if (dit != dynamic_textures.end() && dit->second.tex != nullptr &&
                dit->second.gpu_w == static_cast<int>(tex.width) && dit->second.gpu_h == static_cast<int>(tex.height)) {
                ctx->UpdateSubresource(dit->second.tex, 0, nullptr, raw_rgba.data(),
                    static_cast<UINT>(tex.width * 4u), 0);
                dit->second.pack_id = base_key;
                dit->second.last_used = draw_serial;
                return &dit->second;
            }
            if (dit != dynamic_textures.end()) {
                safe_release(dit->second.tex);
                safe_release(dit->second.srv);
                dynamic_textures.erase(dit);
            }
            D3D11_TEXTURE2D_DESC dtdesc{};
            dtdesc.Width = tex.width;
            dtdesc.Height = tex.height;
            dtdesc.MipLevels = 1;
            dtdesc.ArraySize = 1;
            dtdesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            dtdesc.SampleDesc.Count = 1;
            dtdesc.Usage = D3D11_USAGE_DEFAULT;
            dtdesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA dsub{raw_rgba.data(), static_cast<UINT>(tex.width * 4u), 0};
            CachedGpuTexture dyn{};
            dyn.orig_w = tex.width;
            dyn.orig_h = tex.height;
            dyn.gpu_w = tex.width;
            dyn.gpu_h = tex.height;
            dyn.pack_id = base_key;
            dyn.last_used = draw_serial;
            if (FAILED(dev->CreateTexture2D(&dtdesc, &dsub, &dyn.tex)) ||
                FAILED(dev->CreateShaderResourceView(dyn.tex, nullptr, &dyn.srv))) {
                safe_release(dyn.tex);
                safe_release(dyn.srv);
                return nullptr;
            }
            return &dynamic_textures.emplace(norm_addr, dyn).first->second;
        }

        if (auto it = textures.find(cache_key); it != textures.end()) {
            it->second.last_used = draw_serial;
            return &it->second;
        }

        const std::uint32_t *upload_ptr = nullptr;
        int upload_w = tex.width;
        int upload_h = tex.height;
        if (hd_img != nullptr && !hd_img->pixels.empty()) {
            upload_ptr = hd_img->pixels.data();
            upload_w = hd_img->width;
            upload_h = hd_img->height;
        } else {
            if (!decode_texture(memory, tex, raw_rgba) || raw_rgba.empty()) return nullptr;
            pack.maybe_dump_texture(memory, tex, raw_rgba.data());
            (void)patch_in_game_button_prompts(raw_rgba, tex.width, tex.height,
                static_cast<PromptStyle>(std::clamp(cfg.prompt_style, 0, 3)));
            if (active_xbrz >= 2) {
                upscale_texture_2d(raw_rgba.data(), tex.width, tex.height, active_xbrz, xbrz_scratch, upload_w, upload_h);
                upload_ptr = xbrz_scratch.data();
            } else {
                upload_ptr = raw_rgba.data();
            }
        }

        if (textures.size() >= kMaxGpuTextures) {
            auto oldest = std::min_element(textures.begin(), textures.end(),
                [](const auto &a, const auto &b) { return a.second.last_used < b.second.last_used; });
            if (oldest != textures.end()) {
                safe_release(oldest->second.tex);
                safe_release(oldest->second.srv);
                textures.erase(oldest);
            }
        }

        D3D11_TEXTURE2D_DESC tdesc{};
        tdesc.Width = static_cast<UINT>(upload_w);
        tdesc.Height = static_cast<UINT>(upload_h);
        tdesc.MipLevels = 1;
        tdesc.ArraySize = 1;
        tdesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        tdesc.SampleDesc.Count = 1;
        tdesc.Usage = D3D11_USAGE_IMMUTABLE;
        tdesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA sub{};
        sub.pSysMem = upload_ptr;
        sub.SysMemPitch = static_cast<UINT>(upload_w * 4);

        CachedGpuTexture gpu_tex{};
        gpu_tex.orig_w = tex.width;
        gpu_tex.orig_h = tex.height;
        gpu_tex.gpu_w = upload_w;
        gpu_tex.gpu_h = upload_h;
        gpu_tex.pack_id = pack_id;
        gpu_tex.last_used = draw_serial;
        if (FAILED(dev->CreateTexture2D(&tdesc, &sub, &gpu_tex.tex)) ||
            FAILED(dev->CreateShaderResourceView(gpu_tex.tex, nullptr, &gpu_tex.srv))) {
            safe_release(gpu_tex.tex);
            safe_release(gpu_tex.srv);
            return nullptr;
        }
        return &textures.emplace(cache_key, gpu_tex).first->second;
    }

    void latch_scene_snapshot(ID3D11ShaderResourceView *src_srv, int w, int h) {
        if (src_srv == nullptr || w <= 0 || h <= 0) return;
        ID3D11Resource *src_res = nullptr;
        src_srv->GetResource(&src_res);
        if (src_res == nullptr) return;

        if (curr_scene_tex == nullptr || curr_scene_w != w || curr_scene_h != h) {
            safe_release(curr_scene_srv);
            safe_release(curr_scene_tex);
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = static_cast<UINT>(w);
            desc.Height = static_cast<UINT>(h);
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (SUCCEEDED(dev->CreateTexture2D(&desc, nullptr, &curr_scene_tex))) {
                dev->CreateShaderResourceView(curr_scene_tex, nullptr, &curr_scene_srv);
                curr_scene_w = w;
                curr_scene_h = h;
            }
        }
        if (curr_scene_tex != nullptr && curr_scene_srv != nullptr) {
            ctx->CopyResource(curr_scene_tex, src_res);
            active_scene_srv = curr_scene_srv;
            active_scene_w = w;
            active_scene_h = h;
        }
        src_res->Release();
    }
#endif
};

D3D11GpuBackend::D3D11GpuBackend() : impl_(new Impl()) {}

D3D11GpuBackend::~D3D11GpuBackend() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool D3D11GpuBackend::active() const noexcept {
#if defined(_WIN32)
    return impl_ != nullptr && impl_->dev != nullptr && impl_->swapchain != nullptr;
#else
    return false;
#endif
}

bool D3D11GpuBackend::initialize(SDL_Window *window, const std::string &game_title, const HwGpuSettings &settings) {
    shutdown();
    settings_ = settings;
    settings_.internal_scale = std::clamp(settings_.internal_scale, 1, 4);
#if !defined(_WIN32) || !defined(P2_HAS_SDL3)
    (void)window;
    (void)game_title;
    return false;
#else
    if (window == nullptr) return false;
    HWND hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (hwnd == nullptr) return false;

    int win_w = 960, win_h = 544;
    SDL_GetWindowSizeInPixels(window, &win_w, &win_h);
    out_w_ = std::max(win_w, 1);
    out_h_ = std::max(win_h, 1);

    DXGI_SWAP_CHAIN_DESC scd{};
    scd.BufferCount = 2;
    scd.BufferDesc.Width = static_cast<UINT>(out_w_);
    scd.BufferDesc.Height = static_cast<UINT>(out_h_);
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
        D3D11_SDK_VERSION, &scd, &impl_->swapchain, &impl_->dev, nullptr, &impl_->ctx);
    if (FAILED(hr)) {
        // Fallback without FLIP_DISCARD on older Win7/DXGI drivers.
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        scd.BufferCount = 1;
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
            D3D11_SDK_VERSION, &scd, &impl_->swapchain, &impl_->dev, nullptr, &impl_->ctx);
    }
    if (FAILED(hr) || impl_->dev == nullptr || impl_->swapchain == nullptr) {
        std::cerr << "[d3d11] Failed to initialize hardware device (hr=0x" << std::hex << hr << std::dec << ")\n";
        shutdown();
        return false;
    }

    impl_->window = window;
    impl_->hwnd = hwnd;

    ID3D11Texture2D *bb = nullptr;
    hr = impl_->swapchain->GetBuffer(0, IID_ID3D11Texture2D, reinterpret_cast<void **>(&bb));
    if (FAILED(hr) || bb == nullptr || FAILED(impl_->dev->CreateRenderTargetView(bb, nullptr, &impl_->backbuffer_rtv))) {
        safe_release(bb);
        shutdown();
        return false;
    }
    bb->Release();

    const auto compile_shader = [](const char *src, const char *entry, const char *target, ID3DBlob **blob) -> bool {
        ID3DBlob *err = nullptr;
        HRESULT res = D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, entry, target,
            D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, blob, &err);
        if (FAILED(res)) {
            if (err != nullptr) {
                std::cerr << "[d3d11] Shader error (" << entry << "): "
                          << static_cast<const char *>(err->GetBufferPointer()) << "\n";
                err->Release();
            }
            return false;
        }
        safe_release(err);
        return true;
    };

    ID3DBlob *vsb = nullptr, *psb = nullptr;
    if (!compile_shader(kGeShaderHlsl, "VSMain", "vs_4_0", &vsb) ||
        !compile_shader(kGeShaderHlsl, "PSMain", "ps_4_0", &psb)) {
        safe_release(vsb);
        safe_release(psb);
        shutdown();
        return false;
    }
    impl_->dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &impl_->ge_vs);
    impl_->dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &impl_->ge_ps);
    const D3D11_INPUT_ELEMENT_DESC ge_ied[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(GeVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(GeVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(GeVertex, col), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    impl_->dev->CreateInputLayout(ge_ied, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &impl_->ge_il);
    vsb->Release();
    psb->Release();

    if (!compile_shader(kPostShaderHlsl, "VSMain", "vs_4_0", &vsb) ||
        !compile_shader(kPostShaderHlsl, "PSMain", "ps_4_0", &psb)) {
        safe_release(vsb);
        safe_release(psb);
        shutdown();
        return false;
    }
    impl_->dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &impl_->post_vs);
    impl_->dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &impl_->post_ps);
    const D3D11_INPUT_ELEMENT_DESC post_ied[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(PostVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(PostVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    impl_->dev->CreateInputLayout(post_ied, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &impl_->post_il);
    vsb->Release();
    psb->Release();

    if (!compile_shader(kUiShaderHlsl, "VSMain", "vs_4_0", &vsb) ||
        !compile_shader(kUiShaderHlsl, "PSMain", "ps_4_0", &psb)) {
        safe_release(vsb);
        safe_release(psb);
        shutdown();
        return false;
    }
    impl_->dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &impl_->ui_vs);
    impl_->dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &impl_->ui_ps);
    const D3D11_INPUT_ELEMENT_DESC ui_ied[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(UiVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(UiVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(UiVertex, col), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    impl_->dev->CreateInputLayout(ui_ied, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &impl_->ui_il);
    vsb->Release();
    psb->Release();

    D3D11_BUFFER_DESC bdesc{};
    bdesc.Usage = D3D11_USAGE_DYNAMIC;
    bdesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bdesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bdesc.ByteWidth = kDynamicVbCapacity * sizeof(GeVertex);
    impl_->dev->CreateBuffer(&bdesc, nullptr, &impl_->ge_vb);

    bdesc.ByteWidth = 6 * sizeof(PostVertex);
    impl_->dev->CreateBuffer(&bdesc, nullptr, &impl_->post_vb);

    bdesc.ByteWidth = 16384 * sizeof(UiVertex);
    impl_->dev->CreateBuffer(&bdesc, nullptr, &impl_->ui_vb);

    bdesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bdesc.ByteWidth = sizeof(GeConstants);
    impl_->dev->CreateBuffer(&bdesc, nullptr, &impl_->ge_cb);

    bdesc.ByteWidth = sizeof(PostConstants);
    impl_->dev->CreateBuffer(&bdesc, nullptr, &impl_->post_cb);

    const auto make_sampler = [this](D3D11_FILTER f, D3D11_TEXTURE_ADDRESS_MODE addr) {
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = f;
        sd.AddressU = addr;
        sd.AddressV = addr;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        ID3D11SamplerState *s = nullptr;
        impl_->dev->CreateSamplerState(&sd, &s);
        return s;
    };
    impl_->samp_nearest_wrap = make_sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP);
    impl_->samp_nearest_clamp = make_sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP);
    impl_->samp_linear_wrap = make_sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_WRAP);
    impl_->samp_linear_clamp = make_sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP);

    D3D11_RASTERIZER_DESC rdesc{};
    rdesc.FillMode = D3D11_FILL_SOLID;
    rdesc.ScissorEnable = TRUE;
    rdesc.DepthClipEnable = FALSE;
    rdesc.CullMode = D3D11_CULL_NONE;
    impl_->dev->CreateRasterizerState(&rdesc, &impl_->rast_none);
    rdesc.CullMode = D3D11_CULL_BACK;
    rdesc.FrontCounterClockwise = FALSE;
    impl_->dev->CreateRasterizerState(&rdesc, &impl_->rast_cw);
    rdesc.FrontCounterClockwise = TRUE;
    impl_->dev->CreateRasterizerState(&rdesc, &impl_->rast_ccw);

    D3D11_BLEND_DESC uibd{};
    uibd.RenderTarget[0].BlendEnable = TRUE;
    uibd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    uibd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    uibd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    uibd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    uibd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    uibd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    uibd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    impl_->dev->CreateBlendState(&uibd, &impl_->blend_ui);

    // Build 128x64 8-bit alpha atlas (16 cols x 8 rows of 8x8 ASCII glyphs).
    std::array<std::uint8_t, 128 * 64> atlas{};
    for (int ch = 0; ch < 95; ++ch) {
        const int gx = (ch % 16) * 8;
        const int gy = (ch / 16) * 8;
        for (int row = 0; row < 8; ++row) {
            const std::uint8_t bits = kFont8x8[static_cast<std::size_t>(ch)][static_cast<std::size_t>(row)];
            for (int col = 0; col < 8; ++col) {
                atlas[static_cast<std::size_t>(gy + row) * 128u + static_cast<std::size_t>(gx + col)] =
                    ((bits >> (7 - col)) & 1u) ? 255u : 0u;
            }
        }
    }
    D3D11_TEXTURE2D_DESC fdesc{};
    fdesc.Width = 128;
    fdesc.Height = 64;
    fdesc.MipLevels = 1;
    fdesc.ArraySize = 1;
    fdesc.Format = DXGI_FORMAT_R8_UNORM;
    fdesc.SampleDesc.Count = 1;
    fdesc.Usage = D3D11_USAGE_IMMUTABLE;
    fdesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA fsub{atlas.data(), 128, 0};
    if (SUCCEEDED(impl_->dev->CreateTexture2D(&fdesc, &fsub, &impl_->font_tex))) {
        impl_->dev->CreateShaderResourceView(impl_->font_tex, nullptr, &impl_->font_srv);
    }

    D3D11_TEXTURE2D_DESC edesc{};
    edesc.Width = kNativeW;
    edesc.Height = kNativeH;
    edesc.MipLevels = 1;
    edesc.ArraySize = 1;
    edesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    edesc.SampleDesc.Count = 1;
    edesc.Usage = D3D11_USAGE_DEFAULT;
    edesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(impl_->dev->CreateTexture2D(&edesc, nullptr, &impl_->edram_tex))) {
        impl_->dev->CreateShaderResourceView(impl_->edram_tex, nullptr, &impl_->edram_srv);
    }

    tex_pack_.initialize(game_title, settings.mods_dir);
    tex_pack_.set_enabled(settings_.hd_textures);
    return true;
#endif
}

void D3D11GpuBackend::shutdown() {
#if defined(_WIN32)
    if (impl_ == nullptr) return;
    tex_pack_.shutdown();
    if (impl_->swapchain != nullptr) {
        impl_->swapchain->SetFullscreenState(FALSE, nullptr);
    }
    if (impl_->ctx != nullptr) {
        impl_->ctx->ClearState();
        impl_->ctx->Flush();
    }
    impl_->destroy_targets();
    impl_->destroy_textures();
    for (auto &[k, s] : impl_->ds_cache) { (void)k; safe_release(s); }
    impl_->ds_cache.clear();
    for (auto &[k, s] : impl_->blend_cache) { (void)k; safe_release(s); }
    impl_->blend_cache.clear();
    safe_release(impl_->curr_scene_srv); impl_->curr_scene_srv = nullptr;
    safe_release(impl_->curr_scene_tex); impl_->curr_scene_tex = nullptr;
    safe_release(impl_->prev_scene_srv); impl_->prev_scene_srv = nullptr;
    safe_release(impl_->prev_scene_tex); impl_->prev_scene_tex = nullptr;
    safe_release(impl_->flow_coarse_srv); impl_->flow_coarse_srv = nullptr;
    safe_release(impl_->flow_coarse_rtv); impl_->flow_coarse_rtv = nullptr;
    safe_release(impl_->flow_coarse_tex); impl_->flow_coarse_tex = nullptr;
    safe_release(impl_->flow_raw_srv); impl_->flow_raw_srv = nullptr;
    safe_release(impl_->flow_raw_rtv); impl_->flow_raw_rtv = nullptr;
    safe_release(impl_->flow_raw_tex); impl_->flow_raw_tex = nullptr;
    safe_release(impl_->flow_srv); impl_->flow_srv = nullptr;
    safe_release(impl_->flow_rtv); impl_->flow_rtv = nullptr;
    safe_release(impl_->flow_tex); impl_->flow_tex = nullptr;
    safe_release(impl_->fg_srv); impl_->fg_srv = nullptr;
    safe_release(impl_->fg_rtv); impl_->fg_rtv = nullptr;
    safe_release(impl_->fg_tex); impl_->fg_tex = nullptr;
    safe_release(impl_->aa_srv); impl_->aa_srv = nullptr;
    safe_release(impl_->aa_rtv); impl_->aa_rtv = nullptr;
    safe_release(impl_->aa_tex); impl_->aa_tex = nullptr;
    safe_release(impl_->aa2_srv); impl_->aa2_srv = nullptr;
    safe_release(impl_->aa2_rtv); impl_->aa2_rtv = nullptr;
    safe_release(impl_->aa2_tex); impl_->aa2_tex = nullptr;
    safe_release(impl_->upscale_srv); impl_->upscale_srv = nullptr;
    safe_release(impl_->upscale_rtv); impl_->upscale_rtv = nullptr;
    safe_release(impl_->upscale_tex); impl_->upscale_tex = nullptr;
    impl_->curr_scene_w = 0;
    impl_->curr_scene_h = 0;
    impl_->prev_scene_w = 0;
    impl_->prev_scene_h = 0;
    impl_->flow_coarse_w = 0;
    impl_->flow_coarse_h = 0;
    impl_->flow_raw_w = 0;
    impl_->flow_raw_h = 0;
    impl_->flow_w = 0;
    impl_->flow_h = 0;
    impl_->flow_dirty = true;
    impl_->fg_w = 0;
    impl_->fg_h = 0;
    impl_->aa_w = 0;
    impl_->aa_h = 0;
    impl_->aa2_w = 0;
    impl_->aa2_h = 0;
    impl_->upscale_w = 0;
    impl_->upscale_h = 0;
    impl_->active_scene_srv = nullptr;
    impl_->active_scene_w = static_cast<int>(kNativeW);
    impl_->active_scene_h = static_cast<int>(kNativeH);
    impl_->have_prev_scene = false;
    impl_->draw_serial = 0u;
    impl_->ge_verts.clear();
    impl_->ui_verts.clear();
    safe_release(impl_->edram_srv); impl_->edram_srv = nullptr;
    safe_release(impl_->edram_tex); impl_->edram_tex = nullptr;
    safe_release(impl_->font_srv); impl_->font_srv = nullptr;
    safe_release(impl_->font_tex); impl_->font_tex = nullptr;
    safe_release(impl_->blend_ui); impl_->blend_ui = nullptr;
    safe_release(impl_->rast_none); impl_->rast_none = nullptr;
    safe_release(impl_->rast_cw); impl_->rast_cw = nullptr;
    safe_release(impl_->rast_ccw); impl_->rast_ccw = nullptr;
    safe_release(impl_->samp_nearest_wrap); impl_->samp_nearest_wrap = nullptr;
    safe_release(impl_->samp_nearest_clamp); impl_->samp_nearest_clamp = nullptr;
    safe_release(impl_->samp_linear_wrap); impl_->samp_linear_wrap = nullptr;
    safe_release(impl_->samp_linear_clamp); impl_->samp_linear_clamp = nullptr;
    safe_release(impl_->ge_vb); impl_->ge_vb = nullptr;
    safe_release(impl_->ge_cb); impl_->ge_cb = nullptr;
    safe_release(impl_->ge_il); impl_->ge_il = nullptr;
    safe_release(impl_->ge_vs); impl_->ge_vs = nullptr;
    safe_release(impl_->ge_ps); impl_->ge_ps = nullptr;
    safe_release(impl_->post_vb); impl_->post_vb = nullptr;
    safe_release(impl_->post_cb); impl_->post_cb = nullptr;
    safe_release(impl_->post_il); impl_->post_il = nullptr;
    safe_release(impl_->post_vs); impl_->post_vs = nullptr;
    safe_release(impl_->post_ps); impl_->post_ps = nullptr;
    safe_release(impl_->ui_vb); impl_->ui_vb = nullptr;
    safe_release(impl_->ui_il); impl_->ui_il = nullptr;
    safe_release(impl_->ui_vs); impl_->ui_vs = nullptr;
    safe_release(impl_->ui_ps); impl_->ui_ps = nullptr;
    safe_release(impl_->backbuffer_rtv); impl_->backbuffer_rtv = nullptr;
    safe_release(impl_->swapchain); impl_->swapchain = nullptr;
    safe_release(impl_->ctx); impl_->ctx = nullptr;
    safe_release(impl_->dev); impl_->dev = nullptr;
    impl_->window = nullptr;
    impl_->hwnd = nullptr;
#endif
}

void D3D11GpuBackend::update_settings(const HwGpuSettings &settings) {
#if defined(_WIN32)
    const bool tex_dirty = (settings_.xbrz_scale != settings.xbrz_scale) ||
                           (settings_.hd_textures != settings.hd_textures) ||
                           (settings_.prompt_style != settings.prompt_style);
    settings_ = settings;
    settings_.internal_scale = std::clamp(settings_.internal_scale, 1, 4);
    tex_pack_.set_enabled(settings_.hd_textures);
    if (tex_dirty && impl_ != nullptr && impl_->dev != nullptr) {
        impl_->destroy_textures();
    }
#else
    settings_ = settings;
#endif
}

void D3D11GpuBackend::on_window_resized() {
#if defined(_WIN32) && defined(P2_HAS_SDL3)
    if (!active() || impl_->window == nullptr) return;
    int win_w = 1, win_h = 1;
    SDL_GetWindowSizeInPixels(impl_->window, &win_w, &win_h);
    if (win_w > 0 && win_h > 0 && (win_w != out_w_ || win_h != out_h_)) {
        out_w_ = win_w;
        out_h_ = win_h;
        impl_->init_swapchain_rtv(out_w_, out_h_);
    }
#endif
}

void D3D11GpuBackend::apply_transfer(const psprecomp::GuestMemory &memory, const BlockTransfer &transfer) {
    (void)memory;
    (void)transfer;
    // Future optimization: direct GPU-to-GPU RT blit for VRAM copies if needed.
}

void D3D11GpuBackend::apply_draw(const psprecomp::GuestMemory &memory, const DrawCall &call) {
#if !defined(_WIN32)
    (void)memory; (void)call;
#else
    if (!active() || call.vertices.empty() || call.target.color_address == 0u) return;

    const int scale = settings_.internal_scale;
    GpuRenderTarget *rt = impl_->get_or_create_target(call.target.color_address, scale);
    if (rt == nullptr) return;
    rt->drawn_this_frame = true;

    const CachedGpuTexture *tex = (!call.clear_mode && call.texture.enabled)
        ? impl_->fetch_texture(memory, call.texture, tex_pack_, settings_)
        : nullptr;
    const bool has_tex = (tex != nullptr && tex->srv != nullptr);

    const std::array<float, 16> mvp = call.through
        ? std::array<float, 16>{}
        : mul_mat4(call.projection, mul_mat4(call.view, call.world));

    const auto xform_vert = [&](const Vertex &src) -> GeVertex {
        GeVertex v{};
        if (call.through) {
            v.x = (src.position[0] / 480.0f) * 2.0f - 1.0f;
            v.y = 1.0f - (src.position[1] / 272.0f) * 2.0f;
            v.z = std::clamp(src.position[2] / 65535.0f, 0.0f, 1.0f);
            v.w = 1.0f;
        } else {
            const auto clip = mul_mat4_vec4(mvp, {src.position[0], src.position[1], src.position[2], 1.0f});
            const float cw = clip[3];
            const float x_off = call.viewport.x_offset - call.viewport.offset_x;
            const float y_off = call.viewport.y_offset - call.viewport.offset_y;
            v.x = ((clip[0] * call.viewport.x_scale + cw * x_off) * (2.0f / 480.0f)) - cw;
            v.y = cw - ((clip[1] * call.viewport.y_scale + cw * y_off) * (2.0f / 272.0f));
            v.z = (clip[2] * call.viewport.z_scale + cw * call.viewport.z_offset) / 65535.0f;
            v.w = cw;
        }
        v.u = src.texcoord[0];
        v.v = src.texcoord[1];
        v.col = src.color;
        return v;
    };

    impl_->ge_verts.clear();
    const std::size_t count = call.indices.empty() ? call.vertices.size() : call.indices.size();
    const auto get_src_vtx = [&](std::size_t idx) -> const Vertex & {
        const std::size_t vi = call.indices.empty() ? idx : call.indices[idx];
        return call.vertices[std::min(vi, call.vertices.size() - 1u)];
    };

    const auto emit = [&](const auto &v) { impl_->ge_verts.push_back(v); };
    const bool thick_lines = scale > 1;
    const bool is_line_or_point = call.primitive == PrimitiveType::Lines ||
        call.primitive == PrimitiveType::LineStrip || call.primitive == PrimitiveType::Points;

    D3D11_PRIMITIVE_TOPOLOGY topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    switch (call.primitive) {
    case PrimitiveType::Triangles:
        for (std::size_t i = 0; i + 2u < count; i += 3u) {
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i)));
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i + 2u)));
        }
        break;
    case PrimitiveType::TriangleStrip:
        for (std::size_t i = 0; i + 2u < count; ++i) {
            const GeVertex v0 = xform_vert(get_src_vtx((i & 1u) ? (i + 1u) : i));
            const GeVertex v1 = xform_vert(get_src_vtx((i & 1u) ? i : (i + 1u)));
            const GeVertex v2 = xform_vert(get_src_vtx(i + 2u));
            impl_->ge_verts.push_back(v0);
            impl_->ge_verts.push_back(v1);
            impl_->ge_verts.push_back(v2);
        }
        break;
    case PrimitiveType::TriangleFan: {
        if (count >= 3u) {
            const GeVertex v0 = xform_vert(get_src_vtx(0u));
            for (std::size_t i = 1u; i + 1u < count; ++i) {
                impl_->ge_verts.push_back(v0);
                impl_->ge_verts.push_back(xform_vert(get_src_vtx(i)));
                impl_->ge_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
            }
        }
        break;
    }
    case PrimitiveType::Sprites:
        for (std::size_t i = 0; i + 1u < count; i += 2u) {
            const GeVertex a = xform_vert(get_src_vtx(i));
            const GeVertex b = xform_vert(get_src_vtx(i + 1u));
            GeVertex tl{a.x, a.y, b.z, b.w, a.u, a.v, b.col};
            GeVertex tr{b.x, a.y, b.z, b.w, b.u, a.v, b.col};
            GeVertex bl{a.x, b.y, b.z, b.w, a.u, b.v, b.col};
            GeVertex br{b.x, b.y, b.z, b.w, b.u, b.v, b.col};
            impl_->ge_verts.push_back(tl);
            impl_->ge_verts.push_back(tr);
            impl_->ge_verts.push_back(bl);
            impl_->ge_verts.push_back(tr);
            impl_->ge_verts.push_back(br);
            impl_->ge_verts.push_back(bl);
        }
        break;
    case PrimitiveType::Lines:
        if (thick_lines) {
            for (std::size_t i = 0; i + 1u < count; i += 2u)
                emit_line_quad(xform_vert(get_src_vtx(i)), xform_vert(get_src_vtx(i + 1u)), call.through, emit);
            break;
        }
        topo = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
        for (std::size_t i = 0; i + 1u < count; i += 2u) {
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i)));
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
        }
        break;
    case PrimitiveType::LineStrip:
        if (thick_lines) {
            for (std::size_t i = 0; i + 1u < count; ++i)
                emit_line_quad(xform_vert(get_src_vtx(i)), xform_vert(get_src_vtx(i + 1u)), call.through, emit);
            break;
        }
        topo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        for (std::size_t i = 0; i < count; ++i) {
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i)));
        }
        break;
    case PrimitiveType::Points:
        if (thick_lines) {
            for (std::size_t i = 0; i < count; ++i) emit_point_quad(xform_vert(get_src_vtx(i)), emit);
            break;
        }
        topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
        for (std::size_t i = 0; i < count; ++i) {
            impl_->ge_verts.push_back(xform_vert(get_src_vtx(i)));
        }
        break;
    }

    if (impl_->ge_verts.empty()) return;
    const std::size_t upload_count = std::min<std::size_t>(impl_->ge_verts.size(), kDynamicVbCapacity);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(impl_->ctx->Map(impl_->ge_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, impl_->ge_verts.data(), upload_count * sizeof(GeVertex));
    impl_->ctx->Unmap(impl_->ge_vb, 0);

    GeConstants cb{};
    cb.flags0[0] = has_tex ? 1u : 0u;
    cb.flags0[1] = call.texture.function;
    cb.flags0[2] = call.texture.alpha_from_texture ? 1u : 0u;
    cb.flags0[3] = call.clear_mode ? 1u : 0u;
    cb.flags1[0] = call.alpha_test.enabled ? 1u : 0u;
    cb.flags1[1] = call.alpha_test.function;
    cb.flags1[2] = call.alpha_test.reference;
    cb.flags1[3] = call.alpha_test.mask;
    const HostBlend blend = host_blend(call.blend);
    cb.flags2[0] = static_cast<std::uint32_t>(blend.source_scale);
    cb.flags2[1] = blend.double_alpha ? 1u : 0u;
    if (has_tex) {
        if (call.through) {
            cb.tex_xform[0] = 1.0f / static_cast<float>(std::max(1, tex->orig_w));
            cb.tex_xform[1] = 1.0f / static_cast<float>(std::max(1, tex->orig_h));
            cb.tex_xform[2] = 0.0f;
            cb.tex_xform[3] = 0.0f;
        } else {
            cb.tex_xform[0] = call.texture.scale_u;
            cb.tex_xform[1] = call.texture.scale_v;
            cb.tex_xform[2] = call.texture.offset_u;
            cb.tex_xform[3] = call.texture.offset_v;
        }
    }
    if (SUCCEEDED(impl_->ctx->Map(impl_->ge_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        impl_->ctx->Unmap(impl_->ge_cb, 0);
    }

    ID3D11RenderTargetView *rtv = rt->rtv;
    impl_->ctx->OMSetRenderTargets(1, &rtv, rt->dsv);

    D3D11_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(rt->w), static_cast<float>(rt->h), 0.0f, 1.0f};
    impl_->ctx->RSSetViewports(1, &vp);

    D3D11_RECT scissor{};
    scissor.left = static_cast<LONG>(std::clamp<std::uint32_t>(call.viewport.scissor_x1, 0u, kNativeW - 1u)) * scale;
    scissor.top = static_cast<LONG>(std::clamp<std::uint32_t>(call.viewport.scissor_y1, 0u, kNativeH - 1u)) * scale;
    scissor.right = static_cast<LONG>(std::clamp<std::uint32_t>(call.viewport.scissor_x2 + 1u, 1u, kNativeW)) * scale;
    scissor.bottom = static_cast<LONG>(std::clamp<std::uint32_t>(call.viewport.scissor_y2 + 1u, 1u, kNativeH)) * scale;
    impl_->ctx->RSSetScissorRects(1, &scissor);

    const bool can_cull = !call.clear_mode && !call.through && call.culling_enabled &&
                          call.primitive != PrimitiveType::Sprites && !is_line_or_point;
    impl_->ctx->RSSetState(can_cull ? (call.cull_clockwise ? impl_->rast_cw : impl_->rast_ccw) : impl_->rast_none);

    impl_->ctx->OMSetDepthStencilState(impl_->get_depth_state(call.depth, call.clear_mode, call.clear_flags), 0);

    float bf[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    if (!call.clear_mode && call.blend.enabled) {
        const std::uint32_t fx = (call.blend.source_factor == 10u) ? call.blend.fixed_source : call.blend.fixed_destination;
        bf[0] = static_cast<float>(fx & 0xFFu) / 255.0f;
        bf[1] = static_cast<float>((fx >> 8u) & 0xFFu) / 255.0f;
        bf[2] = static_cast<float>((fx >> 16u) & 0xFFu) / 255.0f;
        bf[3] = 1.0f;
    }
    impl_->ctx->OMSetBlendState(impl_->get_blend_state(call.blend, call.clear_mode), bf, 0xFFFFFFFFu);

    UINT stride = sizeof(GeVertex), offset = 0;
    impl_->ctx->IASetInputLayout(impl_->ge_il);
    impl_->ctx->IASetVertexBuffers(0, 1, &impl_->ge_vb, &stride, &offset);
    impl_->ctx->IASetPrimitiveTopology(topo);
    impl_->ctx->VSSetShader(impl_->ge_vs, nullptr, 0);
    impl_->ctx->PSSetShader(impl_->ge_ps, nullptr, 0);
    impl_->ctx->VSSetConstantBuffers(0, 1, &impl_->ge_cb);
    impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->ge_cb);

    if (has_tex) {
        const bool use_linear = (settings_.texture_filter != 0) &&
            (call.texture.mag_filter != 0u || call.texture.min_filter != 0u || tex->gpu_w != tex->orig_w);
        const bool clamp_uv = (call.texture.wrap_s != 0u && call.texture.wrap_t != 0u);
        ID3D11SamplerState *samp = use_linear
            ? (clamp_uv ? impl_->samp_linear_clamp : impl_->samp_linear_wrap)
            : (clamp_uv ? impl_->samp_nearest_clamp : impl_->samp_nearest_wrap);
        impl_->ctx->PSSetShaderResources(0, 1, &tex->srv);
        impl_->ctx->PSSetSamplers(0, 1, &samp);
    }

    impl_->ctx->Draw(static_cast<UINT>(upload_count), 0);
#endif
}

void D3D11GpuBackend::begin_display_frame(std::uint32_t fb_addr,
    const std::function<const std::uint32_t*()> &fallback) {
#if !defined(_WIN32)
    (void)fb_addr; (void)fallback;
#else
    if (!active()) return;
    // Rotate previous immutable curr_scene into prev_scene cleanly (pointer + size swap when matching).
    if (impl_->curr_scene_tex != nullptr && impl_->curr_scene_w > 0 && impl_->curr_scene_h > 0) {
        if (impl_->prev_scene_tex == nullptr || impl_->prev_scene_w != impl_->curr_scene_w || impl_->prev_scene_h != impl_->curr_scene_h) {
            safe_release(impl_->prev_scene_tex);
            safe_release(impl_->prev_scene_srv);
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = static_cast<UINT>(impl_->curr_scene_w);
            desc.Height = static_cast<UINT>(impl_->curr_scene_h);
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (SUCCEEDED(impl_->dev->CreateTexture2D(&desc, nullptr, &impl_->prev_scene_tex))) {
                impl_->dev->CreateShaderResourceView(impl_->prev_scene_tex, nullptr, &impl_->prev_scene_srv);
                impl_->prev_scene_w = impl_->curr_scene_w;
                impl_->prev_scene_h = impl_->curr_scene_h;
            }
        }
        if (impl_->prev_scene_tex != nullptr) {
            std::swap(impl_->curr_scene_tex, impl_->prev_scene_tex);
            std::swap(impl_->curr_scene_srv, impl_->prev_scene_srv);
            std::swap(impl_->curr_scene_w, impl_->prev_scene_w);
            std::swap(impl_->curr_scene_h, impl_->prev_scene_h);
            impl_->have_prev_scene = true;
        }
    }

    const std::uint32_t norm = fb_addr & 0x1FFFFFFFu;
    auto it = impl_->targets.find(norm);
    if (it != impl_->targets.end() && it->second.drawn_this_frame && it->second.srv != nullptr) {
        impl_->latch_scene_snapshot(it->second.srv, it->second.w, it->second.h);
    } else if (impl_->edram_tex != nullptr) {
        impl_->ctx->UpdateSubresource(impl_->edram_tex, 0, nullptr, fallback(), kNativeW * 4u, 0);
        impl_->latch_scene_snapshot(impl_->edram_srv, static_cast<int>(kNativeW), static_cast<int>(kNativeH));
    }

    for (auto &[addr, rt] : impl_->targets) {
        (void)addr;
        rt.drawn_this_frame = false;
    }
    impl_->flow_dirty = true;
#endif
}

void D3D11GpuBackend::render_scene_pass(float interp_t, int frame_gen_mode) {
#if !defined(_WIN32)
    (void)interp_t; (void)frame_gen_mode;
#else
    if (!active() || impl_->backbuffer_rtv == nullptr) return;
    on_window_resized();

    const float clear_col[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    impl_->ctx->OMSetRenderTargets(1, &impl_->backbuffer_rtv, nullptr);
    impl_->ctx->ClearRenderTargetView(impl_->backbuffer_rtv, clear_col);

    D3D11_VIEWPORT full_vp{0.0f, 0.0f, static_cast<float>(out_w_), static_cast<float>(out_h_), 0.0f, 1.0f};
    D3D11_RECT full_sc{0, 0, out_w_, out_h_};
    impl_->ctx->RSSetViewports(1, &full_vp);
    impl_->ctx->RSSetScissorRects(1, &full_sc);
    impl_->ctx->RSSetState(impl_->rast_none);
    impl_->ctx->OMSetDepthStencilState(nullptr, 0);
    impl_->ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);

    if (impl_->active_scene_srv == nullptr) return;

    float dst_x = 0.0f, dst_y = 0.0f, dst_w = static_cast<float>(out_w_), dst_h = static_cast<float>(out_h_);
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    if (settings_.scaling_mode == 1 && out_w_ >= static_cast<int>(kNativeW) && out_h_ >= static_cast<int>(kNativeH)) {
        const int s = std::max(1, std::min(out_w_ / static_cast<int>(kNativeW), out_h_ / static_cast<int>(kNativeH)));
        dst_w = static_cast<float>(static_cast<int>(kNativeW) * s);
        dst_h = static_cast<float>(static_cast<int>(kNativeH) * s);
        dst_x = (static_cast<float>(out_w_) - dst_w) * 0.5f;
        dst_y = (static_cast<float>(out_h_) - dst_h) * 0.5f;
    } else if (settings_.scaling_mode == 3) {
        const float target_aspect = static_cast<float>(kNativeW) / static_cast<float>(kNativeH);
        const float win_aspect = out_h_ > 0 ? static_cast<float>(out_w_) / static_cast<float>(out_h_) : target_aspect;
        if (win_aspect > target_aspect) {
            const float keep_v = target_aspect / win_aspect;
            v0 = (1.0f - keep_v) * 0.5f;
            v1 = 1.0f - v0;
        } else {
            const float keep_u = win_aspect / target_aspect;
            u0 = (1.0f - keep_u) * 0.5f;
            u1 = 1.0f - u0;
        }
    } else if (settings_.scaling_mode == 0) {
        const float target_aspect = static_cast<float>(kNativeW) / static_cast<float>(kNativeH);
        const float win_aspect = out_h_ > 0 ? static_cast<float>(out_w_) / static_cast<float>(out_h_) : target_aspect;
        if (win_aspect > target_aspect) {
            dst_h = static_cast<float>(out_h_);
            dst_w = dst_h * target_aspect;
            dst_x = (static_cast<float>(out_w_) - dst_w) * 0.5f;
        } else {
            dst_w = static_cast<float>(out_w_);
            dst_h = dst_w / target_aspect;
            dst_y = (static_cast<float>(out_h_) - dst_h) * 0.5f;
        }
    }

    const int src_w = std::max(1, impl_->active_scene_w);
    const int src_h = std::max(1, impl_->active_scene_h);
    const int dst_iw = std::clamp(static_cast<int>(std::lround(dst_w)), 1, 8192);
    const int dst_ih = std::clamp(static_cast<int>(std::lround(dst_h)), 1, 8192);
    const float x0 = (dst_x / static_cast<float>(out_w_)) * 2.0f - 1.0f;
    const float x1 = ((dst_x + dst_w) / static_cast<float>(out_w_)) * 2.0f - 1.0f;
    const float y0 = 1.0f - (dst_y / static_cast<float>(out_h_)) * 2.0f;
    const float y1 = 1.0f - ((dst_y + dst_h) / static_cast<float>(out_h_)) * 2.0f;
    const float sharp = (settings_.texture_filter == 3) ? 0.85f : (settings_.texture_filter == 4 ? 0.60f : 0.45f);
    const float effective_t = (frame_gen_mode != 0 && impl_->have_prev_scene && impl_->prev_scene_w == src_w &&
                               impl_->prev_scene_h == src_h)
        ? std::clamp(interp_t, 0.0f, 1.0f)
        : 1.0f;
    const bool is_interp = effective_t < 0.999f;
    const bool need_fg_pass = is_interp &&
                              impl_->ensure_post_target(impl_->fg_tex, impl_->fg_rtv, impl_->fg_srv,
                                  impl_->fg_w, impl_->fg_h, src_w, src_h);
    const int active_aa = (settings_.shader_preset == 1 && settings_.aa_mode == 0) ? 1 : settings_.aa_mode;
    const bool need_aa_pass = (active_aa > 0) &&
                              impl_->ensure_post_target(impl_->aa_tex, impl_->aa_rtv, impl_->aa_srv,
                                  impl_->aa_w, impl_->aa_h, src_w, src_h);
    const bool need_aa2_pass = need_aa_pass && (active_aa == 7) &&
                               impl_->ensure_post_target(impl_->aa2_tex, impl_->aa2_rtv, impl_->aa2_srv,
                                   impl_->aa2_w, impl_->aa2_h, src_w, src_h);
    const bool need_upscale_pass = (settings_.texture_filter >= 2) &&
                                   (dst_iw != src_w || dst_ih != src_h) &&
                                   impl_->ensure_post_target(impl_->upscale_tex, impl_->upscale_rtv, impl_->upscale_srv,
                                       impl_->upscale_w, impl_->upscale_h, dst_iw, dst_ih);

    const auto draw_post_pass = [&](ID3D11RenderTargetView *rtv, int vp_w, int vp_h,
                                    const PostVertex (&quad)[6], ID3D11ShaderResourceView *srv0,
                                    ID3D11ShaderResourceView *srv1, ID3D11ShaderResourceView *srv2,
                                    ID3D11SamplerState *samp, const PostConstants &pc) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->post_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, quad, sizeof(quad));
            impl_->ctx->Unmap(impl_->post_vb, 0);
        }
        if (SUCCEEDED(impl_->ctx->Map(impl_->post_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, &pc, sizeof(pc));
            impl_->ctx->Unmap(impl_->post_cb, 0);
        }
        D3D11_VIEWPORT vp{0.0f, 0.0f, static_cast<float>(vp_w), static_cast<float>(vp_h), 0.0f, 1.0f};
        D3D11_RECT sc{0, 0, vp_w, vp_h};
        impl_->ctx->OMSetRenderTargets(1, &rtv, nullptr);
        impl_->ctx->RSSetViewports(1, &vp);
        impl_->ctx->RSSetScissorRects(1, &sc);
        UINT stride = sizeof(PostVertex), offset = 0;
        impl_->ctx->IASetInputLayout(impl_->post_il);
        impl_->ctx->IASetVertexBuffers(0, 1, &impl_->post_vb, &stride, &offset);
        impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        impl_->ctx->VSSetShader(impl_->post_vs, nullptr, 0);
        impl_->ctx->PSSetShader(impl_->post_ps, nullptr, 0);
        impl_->ctx->PSSetConstantBuffers(0, 1, &impl_->post_cb);
        ID3D11ShaderResourceView *srvs[3] = {
            srv0,
            srv1 != nullptr ? srv1 : srv0,
            srv2 != nullptr ? srv2 : srv0,
        };
        impl_->ctx->PSSetShaderResources(0, 3, srvs);
        impl_->ctx->PSSetSamplers(0, 1, &samp);
        impl_->ctx->Draw(6, 0);
        ID3D11ShaderResourceView *null_srvs[3] = {nullptr, nullptr, nullptr};
        impl_->ctx->PSSetShaderResources(0, 3, null_srvs);
    };

    ID3D11ShaderResourceView *stage_srv = impl_->active_scene_srv;
    int stage_w = src_w;
    int stage_h = src_h;
    const float max_mv_uv = 0.08f;
    const float aa_active_f = (active_aa > 0) ? 1.0f : 0.0f;
    const float internal_scale_f = static_cast<float>(settings_.internal_scale);

    if (need_fg_pass) {
        const PostVertex full_quad[6] = {
            {-1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
            { 1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
        };
        ID3D11ShaderResourceView *flow_for_fg = stage_srv;
        int effective_fg_mode = frame_gen_mode;
        if (frame_gen_mode == 1) {
            const int coarse_w = std::max(30, src_w / 16);
            const int coarse_h = std::max(17, src_h / 16);
            const int fine_w = std::max(60, src_w / 8);
            const int fine_h = std::max(34, src_h / 8);
            const bool flow_resized = (impl_->flow_coarse_w != coarse_w || impl_->flow_coarse_h != coarse_h ||
                                       impl_->flow_raw_w != fine_w || impl_->flow_raw_h != fine_h ||
                                       impl_->flow_w != fine_w || impl_->flow_h != fine_h);
            const bool flow_ok =
                impl_->ensure_post_target(impl_->flow_coarse_tex, impl_->flow_coarse_rtv, impl_->flow_coarse_srv,
                    impl_->flow_coarse_w, impl_->flow_coarse_h, coarse_w, coarse_h) &&
                impl_->ensure_post_target(impl_->flow_raw_tex, impl_->flow_raw_rtv, impl_->flow_raw_srv,
                    impl_->flow_raw_w, impl_->flow_raw_h, fine_w, fine_h) &&
                impl_->ensure_post_target(impl_->flow_tex, impl_->flow_rtv, impl_->flow_srv,
                    impl_->flow_w, impl_->flow_h, fine_w, fine_h);
            if (flow_ok) {
                if (impl_->flow_dirty || flow_resized) {
                    PostConstants fc{};
                    fc.src_info[0] = 1.0f / static_cast<float>(src_w);
                    fc.src_info[1] = 1.0f / static_cast<float>(src_h);
                    fc.src_info[2] = static_cast<float>(src_w);
                    fc.src_info[3] = static_cast<float>(src_h);
                    fc.out_info[0] = static_cast<float>(coarse_w);
                    fc.out_info[1] = static_cast<float>(coarse_h);
                    fc.out_info[2] = static_cast<float>(settings_.shader_preset);
                    fc.out_info[3] = effective_t;
                    fc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
                    fc.fsr_info[1] = 1.0f;
                    fc.fsr_info[2] = 4.0f;
                    fc.fsr_info[3] = sharp;
                    fc.aa_info[0] = internal_scale_f;
                    fc.aa_info[1] = aa_active_f;
                    fc.aa_info[2] = max_mv_uv;
                    draw_post_pass(impl_->flow_coarse_rtv, coarse_w, coarse_h, full_quad,
                        stage_srv, impl_->prev_scene_srv, impl_->prev_scene_srv, impl_->samp_linear_clamp, fc);

                    fc.out_info[0] = static_cast<float>(fine_w);
                    fc.out_info[1] = static_cast<float>(fine_h);
                    fc.fsr_info[2] = 5.0f;
                    draw_post_pass(impl_->flow_raw_rtv, fine_w, fine_h, full_quad,
                        stage_srv, impl_->prev_scene_srv, impl_->flow_coarse_srv, impl_->samp_linear_clamp, fc);

                    fc.fsr_info[2] = 6.0f;
                    draw_post_pass(impl_->flow_rtv, fine_w, fine_h, full_quad,
                        stage_srv, impl_->prev_scene_srv, impl_->flow_raw_srv, impl_->samp_linear_clamp, fc);
                    impl_->flow_dirty = false;
                }
                flow_for_fg = impl_->flow_srv;
            } else {
                effective_fg_mode = 2;
            }
        }

        PostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(src_w);
        pc.src_info[1] = 1.0f / static_cast<float>(src_h);
        pc.src_info[2] = static_cast<float>(src_w);
        pc.src_info[3] = static_cast<float>(src_h);
        pc.out_info[0] = static_cast<float>(src_w);
        pc.out_info[1] = static_cast<float>(src_h);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = effective_t;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = static_cast<float>(effective_fg_mode);
        pc.fsr_info[2] = 3.0f;
        pc.fsr_info[3] = sharp;
        pc.aa_info[0] = internal_scale_f;
        pc.aa_info[1] = aa_active_f;
        pc.aa_info[2] = max_mv_uv;
        draw_post_pass(impl_->fg_rtv, src_w, src_h, full_quad, stage_srv,
            impl_->prev_scene_srv, flow_for_fg, impl_->samp_linear_clamp, pc);
        stage_srv = impl_->fg_srv;
    }

    if (need_aa_pass) {
        const PostVertex full_quad[6] = {
            {-1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
            { 1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
        };
        PostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(src_w);
        pc.src_info[1] = 1.0f / static_cast<float>(src_h);
        pc.src_info[2] = static_cast<float>(src_w);
        pc.src_info[3] = static_cast<float>(src_h);
        pc.out_info[0] = static_cast<float>(src_w);
        pc.out_info[1] = static_cast<float>(src_h);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = 1.0f;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = static_cast<float>(active_aa);
        pc.fsr_info[2] = 0.0f;
        pc.fsr_info[3] = sharp;
        pc.aa_info[0] = internal_scale_f;
        pc.aa_info[1] = aa_active_f;
        pc.aa_info[2] = max_mv_uv;
        draw_post_pass(impl_->aa_rtv, src_w, src_h, full_quad, stage_srv,
            stage_srv, nullptr, impl_->samp_linear_clamp, pc);
        stage_srv = impl_->aa_srv;
        if (need_aa2_pass) {
            pc.fsr_info[2] = 7.0f;
            draw_post_pass(impl_->aa2_rtv, src_w, src_h, full_quad, stage_srv,
                stage_srv, nullptr, impl_->samp_linear_clamp, pc);
            stage_srv = impl_->aa2_srv;
        }
    }

    if (need_upscale_pass) {
        const PostVertex crop_quad[6] = {
            {-1.0f, 1.0f, u0, v0}, {1.0f, 1.0f, u1, v0}, {-1.0f, -1.0f, u0, v1},
            { 1.0f, 1.0f, u1, v0}, {1.0f, -1.0f, u1, v1}, {-1.0f, -1.0f, u0, v1},
        };
        PostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(stage_w);
        pc.src_info[1] = 1.0f / static_cast<float>(stage_h);
        pc.src_info[2] = static_cast<float>(stage_w);
        pc.src_info[3] = static_cast<float>(stage_h);
        pc.out_info[0] = static_cast<float>(dst_iw);
        pc.out_info[1] = static_cast<float>(dst_ih);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = 1.0f;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = 0.0f;
        pc.fsr_info[2] = 1.0f;
        pc.fsr_info[3] = sharp;
        pc.aa_info[0] = internal_scale_f;
        pc.aa_info[1] = aa_active_f;
        pc.aa_info[2] = max_mv_uv;
        draw_post_pass(impl_->upscale_rtv, dst_iw, dst_ih, crop_quad, stage_srv,
            stage_srv, nullptr, impl_->samp_linear_clamp, pc);
        stage_srv = impl_->upscale_srv;
        stage_w = dst_iw;
        stage_h = dst_ih;
        u0 = 0.0f; v0 = 0.0f; u1 = 1.0f; v1 = 1.0f;
    }

    const PostVertex final_quad[6] = {
        {x0, y0, u0, v0}, {x1, y0, u1, v0}, {x0, y1, u0, v1},
        {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1},
    };
    PostConstants pc{};
    pc.src_info[0] = 1.0f / static_cast<float>(stage_w);
    pc.src_info[1] = 1.0f / static_cast<float>(stage_h);
    pc.src_info[2] = static_cast<float>(stage_w);
    pc.src_info[3] = static_cast<float>(stage_h);
    pc.out_info[0] = static_cast<float>(dst_iw);
    pc.out_info[1] = static_cast<float>(dst_ih);
    pc.out_info[2] = static_cast<float>(settings_.shader_preset);
    pc.out_info[3] = 1.0f;
    pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
    pc.fsr_info[1] = 0.0f;
    pc.fsr_info[2] = 2.0f;
    pc.fsr_info[3] = sharp;
    pc.aa_info[0] = internal_scale_f;
    pc.aa_info[1] = aa_active_f;
    pc.aa_info[2] = max_mv_uv;
    ID3D11SamplerState *samp = (settings_.texture_filter == 0)
        ? impl_->samp_nearest_clamp
        : impl_->samp_linear_clamp;
    draw_post_pass(impl_->backbuffer_rtv, out_w_, out_h_, final_quad, stage_srv, stage_srv, nullptr, samp, pc);
#endif
}

void D3D11GpuBackend::begin_overlay(float ui_scale, float logical_w, float logical_h) {
#if !defined(_WIN32)
    (void)ui_scale; (void)logical_w; (void)logical_h;
#else
    (void)ui_scale;
    if (!active()) return;
    impl_->ui_verts.clear();
    impl_->ui_logical_w = std::max(logical_w, 1.0f);
    impl_->ui_logical_h = std::max(logical_h, 1.0f);
#endif
}

void D3D11GpuBackend::fill_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
#if !defined(_WIN32)
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)g; (void)b; (void)a;
#else
    if (!active() || a == 0u || w <= 0.0f || h <= 0.0f) return;
    const float x0 = (x / impl_->ui_logical_w) * 2.0f - 1.0f;
    const float x1 = ((x + w) / impl_->ui_logical_w) * 2.0f - 1.0f;
    const float y0 = 1.0f - (y / impl_->ui_logical_h) * 2.0f;
    const float y1 = 1.0f - ((y + h) / impl_->ui_logical_h) * 2.0f;
    const std::uint32_t col = static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8u) |
                              (static_cast<std::uint32_t>(b) << 16u) | (static_cast<std::uint32_t>(a) << 24u);
    impl_->ui_verts.push_back({x0, y0, -1.0f, -1.0f, col});
    impl_->ui_verts.push_back({x1, y0, -1.0f, -1.0f, col});
    impl_->ui_verts.push_back({x0, y1, -1.0f, -1.0f, col});
    impl_->ui_verts.push_back({x1, y0, -1.0f, -1.0f, col});
    impl_->ui_verts.push_back({x1, y1, -1.0f, -1.0f, col});
    impl_->ui_verts.push_back({x0, y1, -1.0f, -1.0f, col});
#endif
}

void D3D11GpuBackend::stroke_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    constexpr float t = 1.0f;
    fill_rect(x, y, w, t, r, g, b, a);
    fill_rect(x, y + h - t, w, t, r, g, b, a);
    fill_rect(x, y, t, h, r, g, b, a);
    fill_rect(x + w - t, y, t, h, r, g, b, a);
}

void D3D11GpuBackend::draw_text(float x, float y, const char *text, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
#if !defined(_WIN32)
    (void)x; (void)y; (void)text; (void)r; (void)g; (void)b; (void)a;
#else
    if (!active() || text == nullptr || a == 0u) return;
    const std::uint32_t col = static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8u) |
                              (static_cast<std::uint32_t>(b) << 16u) | (static_cast<std::uint32_t>(a) << 24u);
    float cx = x;
    for (const char *p = text; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c >= 0x20u && c <= 0x7Eu) {
            const int idx = static_cast<int>(c - 0x20u);
            const float u0 = static_cast<float>((idx % 16) * 8) / 128.0f;
            const float v0 = static_cast<float>((idx / 16) * 8) / 64.0f;
            const float u1 = u0 + 8.0f / 128.0f;
            const float v1 = v0 + 8.0f / 64.0f;

            const float x0 = (cx / impl_->ui_logical_w) * 2.0f - 1.0f;
            const float x1 = ((cx + 8.0f) / impl_->ui_logical_w) * 2.0f - 1.0f;
            const float y0 = 1.0f - (y / impl_->ui_logical_h) * 2.0f;
            const float y1 = 1.0f - ((y + 8.0f) / impl_->ui_logical_h) * 2.0f;

            impl_->ui_verts.push_back({x0, y0, u0, v0, col});
            impl_->ui_verts.push_back({x1, y0, u1, v0, col});
            impl_->ui_verts.push_back({x0, y1, u0, v1, col});
            impl_->ui_verts.push_back({x1, y0, u1, v0, col});
            impl_->ui_verts.push_back({x1, y1, u1, v1, col});
            impl_->ui_verts.push_back({x0, y1, u0, v1, col});
        }
        cx += 8.0f;
    }
#endif
}

void D3D11GpuBackend::flush_overlay() {
#if defined(_WIN32)
    if (!active()) return;
    if (!impl_->ui_verts.empty() && impl_->backbuffer_rtv != nullptr) {
        const std::size_t count = std::min<std::size_t>(impl_->ui_verts.size(), 16384u);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(impl_->ctx->Map(impl_->ui_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, impl_->ui_verts.data(), count * sizeof(UiVertex));
            impl_->ctx->Unmap(impl_->ui_vb, 0);

            impl_->ctx->OMSetRenderTargets(1, &impl_->backbuffer_rtv, nullptr);
            impl_->ctx->OMSetBlendState(impl_->blend_ui, nullptr, 0xFFFFFFFFu);
            UINT stride = sizeof(UiVertex), offset = 0;
            impl_->ctx->IASetInputLayout(impl_->ui_il);
            impl_->ctx->IASetVertexBuffers(0, 1, &impl_->ui_vb, &stride, &offset);
            impl_->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            impl_->ctx->VSSetShader(impl_->ui_vs, nullptr, 0);
            impl_->ctx->PSSetShader(impl_->ui_ps, nullptr, 0);
            impl_->ctx->PSSetShaderResources(0, 1, &impl_->font_srv);
            impl_->ctx->PSSetSamplers(0, 1, &impl_->samp_nearest_clamp);
            impl_->ctx->Draw(static_cast<UINT>(count), 0);
        }
    }
    impl_->ui_verts.clear();
#endif
}

bool D3D11GpuBackend::present(bool allow_vsync, bool nonblocking) {
#if defined(_WIN32)
    if (!active()) return false;
    return impl_->swapchain->Present((allow_vsync && settings_.vsync) ? 1u : 0u,
        nonblocking ? DXGI_PRESENT_DO_NOT_WAIT : 0u) == S_OK;
#else
    (void)allow_vsync; (void)nonblocking;
    return false;
#endif
}

void D3D11GpuBackend::end_overlay_and_present() {
    flush_overlay();
    present();
}

bool D3D11GpuBackend::capture_backbuffer_rgba(std::vector<std::uint32_t> &out_rgba, int &out_w, int &out_h) {
#if !defined(_WIN32)
    (void)out_rgba; (void)out_w; (void)out_h;
    return false;
#else
    if (!active()) return false;
    ID3D11Texture2D *bb = nullptr;
    if (FAILED(impl_->swapchain->GetBuffer(0, IID_ID3D11Texture2D, reinterpret_cast<void **>(&bb))) || bb == nullptr) {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    bb->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *staging = nullptr;
    if (FAILED(impl_->dev->CreateTexture2D(&desc, nullptr, &staging)) || staging == nullptr) {
        bb->Release();
        return false;
    }
    impl_->ctx->CopyResource(staging, bb);
    bb->Release();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    bool ok = false;
    if (SUCCEEDED(impl_->ctx->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        out_w = static_cast<int>(desc.Width);
        out_h = static_cast<int>(desc.Height);
        out_rgba.resize(static_cast<std::size_t>(out_w) * static_cast<std::size_t>(out_h));
        const auto *src_bytes = static_cast<const std::uint8_t *>(mapped.pData);
        for (int y = 0; y < out_h; ++y) {
            std::memcpy(out_rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(out_w),
                src_bytes + static_cast<std::size_t>(y) * mapped.RowPitch,
                static_cast<std::size_t>(out_w) * 4u);
        }
        impl_->ctx->Unmap(staging, 0);
        ok = true;
    }
    staging->Release();
    return ok;
#endif
}

} // namespace p2_psp::gpu
