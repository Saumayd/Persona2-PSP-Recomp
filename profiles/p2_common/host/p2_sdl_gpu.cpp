#include "p2_sdl_gpu.hpp"
#include "p2_font_atlas.hpp"
#include "p2_ge_blend.hpp"
#include "p2_line_quads.hpp"
#include "p2_prompt_glyphs.hpp"
#include "p2_smaa_lut.hpp"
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
#include <span>
#include <unordered_map>

#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
#include <stdint.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include "p2_ge_vert_spv.hpp"
#include "p2_ge_frag_spv.hpp"
#include "p2_post_vert_spv.hpp"
#include "p2_post_frag_spv.hpp"
#include "p2_flow_comp_spv.hpp"
#include "p2_ui_vert_spv.hpp"
#include "p2_ui_frag_spv.hpp"
#if defined(P2_HAS_D3D12_GPU)
#include "p2_ge_vert_dxil.hpp"
#include "p2_ge_frag_dxil.hpp"
#include "p2_post_vert_dxil.hpp"
#include "p2_post_frag_dxil.hpp"
#include "p2_flow_comp_dxil.hpp"
#include "p2_ui_vert_dxil.hpp"
#include "p2_ui_frag_dxil.hpp"
#endif
#endif

namespace p2_psp::gpu {
namespace {

constexpr std::uint32_t kNativeW = 480u;
constexpr std::uint32_t kNativeH = 272u;
constexpr std::size_t kMaxTextures = 768u;

#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)

constexpr std::array<std::array<std::uint8_t, 8>, 95> kFont8x8{{
    {{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}}, {{0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}},
    {{0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}}, {{0x24,0x7E,0x24,0x24,0x7E,0x24,0x00,0x00}},
    {{0x18,0x3E,0x58,0x3C,0x1A,0x7C,0x18,0x00}}, {{0x62,0x64,0x08,0x10,0x26,0x46,0x00,0x00}},
    {{0x30,0x48,0x30,0x5A,0x44,0x3A,0x00,0x00}}, {{0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}},
    {{0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}}, {{0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}},
    {{0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}}, {{0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}},
    {{0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}}, {{0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}},
    {{0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}}, {{0x02,0x04,0x08,0x10,0x20,0x40,0x00,0x00}},
    {{0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}}, {{0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}},
    {{0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}}, {{0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}},
    {{0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}}, {{0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}},
    {{0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}}, {{0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}},
    {{0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}}, {{0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}},
    {{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}}, {{0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}},
    {{0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}}, {{0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}},
    {{0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}}, {{0x3C,0x66,0x06,0x0C,0x18,0x00,0x18,0x00}},
    {{0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0x00}}, {{0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}},
    {{0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}}, {{0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}},
    {{0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}}, {{0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00}},
    {{0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00}}, {{0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}},
    {{0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}}, {{0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}},
    {{0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}}, {{0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}},
    {{0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}}, {{0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}},
    {{0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}}, {{0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
    {{0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}}, {{0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}},
    {{0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}}, {{0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}},
    {{0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}}, {{0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}},
    {{0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}}, {{0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}},
    {{0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}}, {{0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}},
    {{0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}}, {{0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}},
    {{0x40,0x20,0x10,0x08,0x04,0x02,0x00,0x00}}, {{0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}},
    {{0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}}, {{0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00}},
    {{0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}}, {{0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}},
    {{0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}}, {{0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}},
    {{0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}}, {{0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}},
    {{0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0x00}}, {{0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}},
    {{0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}}, {{0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}},
    {{0x0C,0x00,0x1C,0x0C,0x0C,0x6C,0x38,0x00}}, {{0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}},
    {{0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}}, {{0x00,0x00,0x66,0x7F,0x6B,0x63,0x63,0x00}},
    {{0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}}, {{0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}},
    {{0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}}, {{0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}},
    {{0x00,0x00,0x7C,0x66,0x60,0x60,0x60,0x00}}, {{0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}},
    {{0x30,0x30,0x7C,0x30,0x30,0x30,0x1C,0x00}}, {{0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}},
    {{0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}}, {{0x00,0x00,0x63,0x63,0x6B,0x7F,0x36,0x00}},
    {{0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}}, {{0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}},
    {{0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}}, {{0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}},
    {{0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}}, {{0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}},
    {{0x00,0x32,0x4C,0x00,0x00,0x00,0x00,0x00}},
}};

struct SdlGeVertex {
    float x, y, z, w;
    float u, v;
    std::uint32_t col;
};

struct SdlPostVertex {
    float x, y, u, v;
};

struct SdlUiVertex {
    float x, y, u, v;
    std::uint32_t col;
};

struct SdlGeConstants {
    std::uint32_t flags0[4]{};
    std::uint32_t flags1[4]{};
    float tex_xform[4]{1.0f, 1.0f, 0.0f, 0.0f};
    std::uint32_t flags2[4]{};
};

struct SdlPostConstants {
    float src_info[4]{};
    float out_info[4]{};
    float fsr_info[4]{};
    float aa_info[4]{};
    float extra_info[4]{};
};

struct SdlFlowConstants {
    float src_info[4]{};
    float out_info[4]{};
    float extra_info[4]{};
};

struct CachedVkTexture {
    SDL_GPUTexture *tex{};
    int orig_w{};
    int orig_h{};
    int gpu_w{};
    int gpu_h{};
    std::uint64_t pack_id{};
    std::uint64_t last_used{};
};

struct VkRenderTarget {
    SDL_GPUTexture *color{};
    SDL_GPUTexture *mask{};
    SDL_GPUTexture *depth{};
    int w{};
    int h{};
    bool drawn_this_frame{false};
};

struct QueuedGeDraw {
    std::uint32_t target_addr{};
    std::uint32_t vertex_offset{};
    std::uint32_t vertex_count{};
    SDL_GPUPrimitiveType topo{SDL_GPU_PRIMITIVETYPE_TRIANGLELIST};
    SDL_GPUCullMode cull{SDL_GPU_CULLMODE_NONE};
    SDL_GPUFrontFace front_face{SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE};
    SDL_GPUCompareOp depth_func{SDL_GPU_COMPAREOP_GREATER_OR_EQUAL};
    bool depth_test{};
    bool depth_write{};
    bool blend_enabled{};
    std::uint32_t src_factor{};
    std::uint32_t dst_factor{};
    std::uint32_t blend_eq{};
    SDL_FColor blend_const{1.0f, 1.0f, 1.0f, 1.0f};
    SDL_Rect scissor{};
    SDL_GPUTexture *tex{};
    bool use_linear{};
    bool clamp_uv{};
    SdlGeConstants ubo{};
};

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

SDL_GPUCompareOp map_vk_depth_func(std::uint32_t fn) noexcept {
    switch (fn) {
    case 0u: return SDL_GPU_COMPAREOP_NEVER;
    case 1u: return SDL_GPU_COMPAREOP_ALWAYS;
    case 2u: return SDL_GPU_COMPAREOP_EQUAL;
    case 3u: return SDL_GPU_COMPAREOP_NOT_EQUAL;
    case 4u: return SDL_GPU_COMPAREOP_LESS;
    case 5u: return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    case 6u: return SDL_GPU_COMPAREOP_GREATER;
    case 7u: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    default: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    }
}

SDL_GPUBlendFactor map_vk_blend_factor(std::uint32_t factor, bool is_src) noexcept {
    switch (factor) {
    case 0u: return is_src ? SDL_GPU_BLENDFACTOR_DST_COLOR : SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 1u: return is_src ? SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 2u: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 3u: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 4u: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 5u: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 6u:
    case 8u: return SDL_GPU_BLENDFACTOR_ONE;
    case 7u:
    case 9u: return SDL_GPU_BLENDFACTOR_ZERO;
    case 10u: return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    default: return is_src ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_ZERO;
    }
}

SDL_GPUBlendOp map_vk_blend_op(std::uint32_t eq) noexcept {
    switch (eq) {
    case 1u: return SDL_GPU_BLENDOP_SUBTRACT;
    case 2u: return SDL_GPU_BLENDOP_REVERSE_SUBTRACT;
    case 3u: return SDL_GPU_BLENDOP_MIN;
    case 4u: return SDL_GPU_BLENDOP_MAX;
    case 0u:
    default: return SDL_GPU_BLENDOP_ADD;
    }
}

#endif

} // namespace

struct SdlGpuBackend::Impl {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    SDL_Window *window{};
    SDL_GPUDevice *dev{};
    SDL_GPUTextureFormat swap_format{SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM};

    SDL_GPUShader *ge_vs{};
    SDL_GPUShader *ge_ps{};
    SDL_GPUShader *post_vs{};
    SDL_GPUShader *post_ps{};
    SDL_GPUShader *ui_vs{};
    SDL_GPUShader *ui_ps{};

    SDL_GPUGraphicsPipeline *post_pipeline{};
    SDL_GPUGraphicsPipeline *ui_pipeline{};
    SDL_GPUComputePipeline *flow_cs{};
    std::unordered_map<std::uint64_t, SDL_GPUGraphicsPipeline *> ge_pipelines;

    SDL_GPUSampler *samp_nearest_wrap{};
    SDL_GPUSampler *samp_nearest_clamp{};
    SDL_GPUSampler *samp_linear_wrap{};
    SDL_GPUSampler *samp_linear_clamp{};

    SDL_GPUTexture *white_tex{};
    SDL_GPUTexture *zero_mask_tex{};
    SDL_GPUTexture *smaa_area_tex{};
    SDL_GPUTexture *font_tex{};
    SDL_GPUTexture *edram_tex{};
    SDL_GPUTexture *prev_scene_tex{};
    SDL_GPUTexture *active_mask_tex{};
    SDL_GPUTexture *flow_proxy_curr_tex{};
    SDL_GPUTexture *flow_proxy_prev_tex{};
    SDL_GPUTexture *flow_coarse_tex{};
    SDL_GPUTexture *flow_raw_tex{};
    SDL_GPUTexture *flow_tex{};
    SDL_GPUTexture *fg_tex{};
    SDL_GPUTexture *aa_tex{};
    SDL_GPUTexture *aa2_tex{};
    SDL_GPUTexture *upscale_tex{};
    SDL_GPUTexture *present_offscreen{};
    int prev_scene_w{};
    int prev_scene_h{};
    int flow_proxy_w{};
    int flow_proxy_h{};
    int flow_proxy_prev_w{};
    int flow_proxy_prev_h{};
    int flow_proxy_qual{-1};
    bool flow_proxy_prev_valid{false};
    bool flow_proxy_curr_fresh{false};
    SDL_GPUFence *frame_fences[2]{};
    std::size_t fence_idx{0u};
    int flow_coarse_w{};
    int flow_coarse_h{};
    int flow_raw_w{};
    int flow_raw_h{};
    int flow_w{};
    int flow_h{};
    int fg_w{};
    int fg_h{};
    int aa_w{};
    int aa_h{};
    int aa2_w{};
    int aa2_h{};
    int upscale_w{};
    int upscale_h{};
    int present_offscreen_w{};
    int present_offscreen_h{};
    bool flow_dirty{true};

    bool ensure_post_tex(SDL_GPUTexture *&tex, int &cur_w, int &cur_h, int req_w, int req_h, bool storage_write = false) {
        if (tex != nullptr && cur_w == req_w && cur_h == req_h) return true;
        if (tex != nullptr) SDL_ReleaseGPUTexture(dev, tex);
        tex = nullptr;
        cur_w = 0;
        cur_h = 0;
        if (req_w <= 0 || req_h <= 0) return false;
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER |
                   (storage_write ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE : 0u);
        ci.width = static_cast<Uint32>(req_w);
        ci.height = static_cast<Uint32>(req_h);
        ci.layer_count_or_depth = 1u;
        ci.num_levels = 1u;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        tex = SDL_CreateGPUTexture(dev, &ci);
        if (tex == nullptr) return false;
        cur_w = req_w;
        cur_h = req_h;
        return true;
    }

    SDL_GPUTexture *active_scene_tex{};
    int active_scene_w{static_cast<int>(kNativeW)};
    int active_scene_h{static_cast<int>(kNativeH)};
    bool have_prev_scene{false};

    SDL_GPUBuffer *ge_vb{};
    std::uint32_t ge_vb_bytes{};
    SDL_GPUBuffer *post_vb{};
    SDL_GPUBuffer *ui_vb{};
    std::uint32_t ui_vb_bytes{};

    SDL_GPUTransferBuffer *ge_xfer{};
    std::uint32_t ge_xfer_bytes{};
    SDL_GPUTransferBuffer *tex_xfer{};
    std::uint32_t tex_xfer_bytes{};
    SDL_GPUTransferBuffer *post_xfer{};
    SDL_GPUTransferBuffer *ui_xfer{};
    std::uint32_t ui_xfer_bytes{};
    bool supports_mailbox{false};
    bool supports_immediate{false};
    SDL_GPUPresentMode cur_present_mode{SDL_GPU_PRESENTMODE_VSYNC};

    [[nodiscard]] SDL_GPUPresentMode pick_present_mode(bool allow_vsync, bool want_vsync) const noexcept {
        const bool is_fullscreen = (window != nullptr) && ((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0);
        if (allow_vsync && want_vsync) {
            if (supports_mailbox) return SDL_GPU_PRESENTMODE_MAILBOX;
            if (!is_fullscreen && supports_immediate) return SDL_GPU_PRESENTMODE_IMMEDIATE;
            return SDL_GPU_PRESENTMODE_VSYNC;
        }
        if (supports_immediate) return SDL_GPU_PRESENTMODE_IMMEDIATE;
        if (supports_mailbox) return SDL_GPU_PRESENTMODE_MAILBOX;
        return SDL_GPU_PRESENTMODE_VSYNC;
    }

    std::unordered_map<std::uint64_t, CachedVkTexture> textures;
    std::unordered_map<std::uint32_t, CachedVkTexture> dynamic_textures;
    std::unordered_map<std::uint32_t, std::pair<std::uint64_t, int>> tex_churn;
    std::unordered_map<std::uint32_t, VkRenderTarget> targets;
    std::vector<SdlGeVertex> queued_verts;
    std::vector<QueuedGeDraw> queued_draws;
    std::vector<SdlUiVertex> ui_verts;
    std::vector<std::uint32_t> xbrz_scratch;

    SDL_GPUCommandBuffer *frame_cmd{};
    SDL_GPUTexture *frame_swap_tex{};
    Uint32 frame_swap_w{};
    Uint32 frame_swap_h{};

    float ui_logical_w{454.0f};
    float ui_logical_h{278.0f};
    std::uint64_t draw_serial{};

    void submit_draws_using(SDL_GPUTexture *texture) {
        // SDL only retains a GPU texture after its draw has been recorded.
        // The guest queue still holds raw handles until then.
        if (texture != nullptr && std::any_of(queued_draws.begin(), queued_draws.end(),
                [texture](const QueuedGeDraw &draw) { return draw.tex == texture; })) {
            flush_queued_ge_draws();
        }
    }

    bool update_rgba_texture(SDL_GPUTexture *tex, const void *rgba, int w, int h) {
        if (tex == nullptr || rgba == nullptr || w <= 0 || h <= 0) return false;
        const std::uint32_t byte_len = static_cast<std::uint32_t>(w) * static_cast<std::uint32_t>(h) * 4u;
        if (tex_xfer == nullptr || tex_xfer_bytes < byte_len) {
            if (tex_xfer != nullptr) SDL_ReleaseGPUTransferBuffer(dev, tex_xfer);
            SDL_GPUTransferBufferCreateInfo tb{};
            tb.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            tb.size = std::max(byte_len, 4u * 1024u * 1024u);
            tex_xfer = SDL_CreateGPUTransferBuffer(dev, &tb);
            tex_xfer_bytes = tb.size;
        }
        if (tex_xfer == nullptr) return false;
        if (void *dst = SDL_MapGPUTransferBuffer(dev, tex_xfer, true)) {
            std::memcpy(dst, rgba, byte_len);
            SDL_UnmapGPUTransferBuffer(dev, tex_xfer);
            SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(dev);
            if (cb != nullptr) {
                SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
                SDL_GPUTextureTransferInfo src{};
                src.transfer_buffer = tex_xfer;
                src.offset = 0u;
                src.pixels_per_row = static_cast<Uint32>(w);
                src.rows_per_layer = static_cast<Uint32>(h);
                SDL_GPUTextureRegion dst_reg{};
                dst_reg.texture = tex;
                dst_reg.w = static_cast<Uint32>(w);
                dst_reg.h = static_cast<Uint32>(h);
                dst_reg.d = 1u;
                SDL_UploadToGPUTexture(cp, &src, &dst_reg, true);
                SDL_EndGPUCopyPass(cp);
                SDL_SubmitGPUCommandBuffer(cb);
                return true;
            }
        }
        return false;
    }

    SDL_GPUTexture *upload_rgba_texture(const void *rgba, int w, int h, bool target_cap = false) {
        if (rgba == nullptr || w <= 0 || h <= 0) return nullptr;
        SDL_GPUTextureCreateInfo tci{};
        tci.type = SDL_GPU_TEXTURETYPE_2D;
        tci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        tci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (target_cap ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0u);
        tci.width = static_cast<Uint32>(w);
        tci.height = static_cast<Uint32>(h);
        tci.layer_count_or_depth = 1u;
        tci.num_levels = 1u;
        tci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        SDL_GPUTexture *tex = SDL_CreateGPUTexture(dev, &tci);
        if (tex == nullptr) return nullptr;
        (void)update_rgba_texture(tex, rgba, w, h);
        return tex;
    }

    VkRenderTarget *get_or_create_target(std::uint32_t addr, int scale) {
        const std::uint32_t norm = addr & 0x1FFFFFFFu;
        const int req_w = static_cast<int>(kNativeW) * std::clamp(scale, 1, 6);
        const int req_h = static_cast<int>(kNativeH) * std::clamp(scale, 1, 6);
        auto &rt = targets[norm];
        if (rt.color != nullptr && rt.mask != nullptr && rt.w == req_w && rt.h == req_h) return &rt;

        if (rt.color != nullptr) {
            flush_queued_ge_draws();
            if (active_scene_tex == rt.color) {
                active_scene_tex = nullptr;
                active_mask_tex = nullptr;
                have_prev_scene = false;
            }
            SDL_ReleaseGPUTexture(dev, rt.color);
        }
        if (rt.mask != nullptr) SDL_ReleaseGPUTexture(dev, rt.mask);
        if (rt.depth != nullptr) SDL_ReleaseGPUTexture(dev, rt.depth);
        rt = VkRenderTarget{};

        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = static_cast<Uint32>(req_w);
        ci.height = static_cast<Uint32>(req_h);
        ci.layer_count_or_depth = 1u;
        ci.num_levels = 1u;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        rt.color = SDL_CreateGPUTexture(dev, &ci);

        ci.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        rt.mask = SDL_CreateGPUTexture(dev, &ci);

        ci.format = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
        ci.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        rt.depth = SDL_CreateGPUTexture(dev, &ci);
        if (rt.color == nullptr || rt.mask == nullptr || rt.depth == nullptr) {
            if (rt.color != nullptr) SDL_ReleaseGPUTexture(dev, rt.color);
            if (rt.mask != nullptr) SDL_ReleaseGPUTexture(dev, rt.mask);
            if (rt.depth != nullptr) SDL_ReleaseGPUTexture(dev, rt.depth);
            rt = VkRenderTarget{};
            return nullptr;
        }
        rt.w = req_w;
        rt.h = req_h;
        return &rt;
    }

    SDL_GPUGraphicsPipeline *get_ge_pipeline(const QueuedGeDraw &d) {
        const std::uint64_t key =
            (static_cast<std::uint64_t>(d.topo) & 0x7ull) |
            ((static_cast<std::uint64_t>(d.cull) & 0x3ull) << 3u) |
            ((static_cast<std::uint64_t>(d.front_face) & 0x1ull) << 5u) |
            ((static_cast<std::uint64_t>(d.depth_func) & 0x7ull) << 6u) |
            ((d.depth_test ? 1ull : 0ull) << 9u) |
            ((d.depth_write ? 1ull : 0ull) << 10u) |
            ((d.blend_enabled ? 1ull : 0ull) << 11u) |
            ((static_cast<std::uint64_t>(d.src_factor) & 0xFull) << 12u) |
            ((static_cast<std::uint64_t>(d.dst_factor) & 0xFull) << 16u) |
            ((static_cast<std::uint64_t>(d.blend_eq) & 0x7ull) << 20u);

        if (auto it = ge_pipelines.find(key); it != ge_pipelines.end()) return it->second;

        SDL_GPUVertexBufferDescription vb_desc{};
        vb_desc.slot = 0;
        vb_desc.pitch = sizeof(SdlGeVertex);
        vb_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

        SDL_GPUVertexAttribute attrs[3]{};
        attrs[0] = {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, static_cast<Uint32>(offsetof(SdlGeVertex, x))};
        attrs[1] = {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(SdlGeVertex, u))};
        attrs[2] = {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, static_cast<Uint32>(offsetof(SdlGeVertex, col))};

        SDL_GPUColorTargetDescription ct[2]{};
        ct[0].format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ct[0].blend_state.enable_blend = d.blend_enabled;
        if (d.blend_enabled) {
            ct[0].blend_state.src_color_blendfactor = map_vk_blend_factor(d.src_factor, true);
            ct[0].blend_state.dst_color_blendfactor = map_vk_blend_factor(d.dst_factor, false);
            ct[0].blend_state.color_blend_op = map_vk_blend_op(d.blend_eq);
            ct[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
            ct[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            ct[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        }
        ct[1].format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        ct[1].blend_state.enable_blend = false;

        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = ge_vs;
        pi.fragment_shader = ge_ps;
        pi.vertex_input_state.vertex_buffer_descriptions = &vb_desc;
        pi.vertex_input_state.num_vertex_buffers = 1;
        pi.vertex_input_state.vertex_attributes = attrs;
        pi.vertex_input_state.num_vertex_attributes = 3;
        pi.primitive_type = d.topo;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
#if defined(P2_ANDROID_APP)
        pi.rasterizer_state.enable_depth_clip = true;
#endif
        pi.rasterizer_state.cull_mode = d.cull;
        pi.rasterizer_state.front_face = d.front_face;
#if !defined(P2_ANDROID_APP)
        pi.rasterizer_state.enable_depth_clip = false;
#endif
        pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pi.depth_stencil_state.enable_depth_test = d.depth_test || d.depth_write;
        pi.depth_stencil_state.enable_depth_write = d.depth_write;
        pi.depth_stencil_state.compare_op = d.depth_test ? d.depth_func : SDL_GPU_COMPAREOP_ALWAYS;
        pi.target_info.color_target_descriptions = ct;
        pi.target_info.num_color_targets = 2;
        pi.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
        pi.target_info.has_depth_stencil_target = true;

        SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(dev, &pi);
        ge_pipelines.emplace(key, pipe);
        return pipe;
    }

    const CachedVkTexture *fetch_texture(const psprecomp::GuestMemory &memory, const TextureState &tex,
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
            if (dit != dynamic_textures.end()) submit_draws_using(dit->second.tex);
            if (dit != dynamic_textures.end() && dit->second.tex != nullptr &&
                dit->second.gpu_w == static_cast<int>(tex.width) && dit->second.gpu_h == static_cast<int>(tex.height)) {
                if (update_rgba_texture(dit->second.tex, raw_rgba.data(), tex.width, tex.height)) {
                    dit->second.pack_id = base_key;
                    dit->second.last_used = draw_serial;
                    return &dit->second;
                }
            }
            if (dit != dynamic_textures.end()) {
                if (dit->second.tex != nullptr) SDL_ReleaseGPUTexture(dev, dit->second.tex);
                dynamic_textures.erase(dit);
            }
            SDL_GPUTexture *dyn_t = upload_rgba_texture(raw_rgba.data(), tex.width, tex.height);
            if (dyn_t == nullptr) return nullptr;
            CachedVkTexture entry{dyn_t, tex.width, tex.height, tex.width, tex.height, base_key, draw_serial};
            return &dynamic_textures.emplace(norm_addr, entry).first->second;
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

        if (textures.size() >= kMaxTextures) {
            auto oldest = std::min_element(textures.begin(), textures.end(),
                [](const auto &a, const auto &b) { return a.second.last_used < b.second.last_used; });
            if (oldest != textures.end()) {
                submit_draws_using(oldest->second.tex);
                if (oldest->second.tex != nullptr) SDL_ReleaseGPUTexture(dev, oldest->second.tex);
                textures.erase(oldest);
            }
        }

        SDL_GPUTexture *gpu_t = upload_rgba_texture(upload_ptr, upload_w, upload_h);
        if (gpu_t == nullptr) return nullptr;
        CachedVkTexture entry{gpu_t, tex.width, tex.height, upload_w, upload_h, pack_id, draw_serial};
        return &textures.emplace(cache_key, entry).first->second;
    }

    void destroy_textures() {
        for (auto &[k, t] : textures) {
            (void)k;
            if (t.tex != nullptr) SDL_ReleaseGPUTexture(dev, t.tex);
        }
        textures.clear();
        for (auto &[a, t] : dynamic_textures) {
            (void)a;
            if (t.tex != nullptr) SDL_ReleaseGPUTexture(dev, t.tex);
        }
        dynamic_textures.clear();
        tex_churn.clear();
    }

    void flush_queued_ge_draws(SDL_GPUTexture *copy_prev_src = nullptr, int copy_w = 0, int copy_h = 0) {
        const bool need_copy = (copy_prev_src != nullptr && prev_scene_tex != nullptr && copy_w > 0 && copy_h > 0);
        if (!need_copy && (queued_draws.empty() || queued_verts.empty())) {
            queued_draws.clear();
            queued_verts.clear();
            return;
        }
        const bool has_draws = !queued_draws.empty() && !queued_verts.empty();
        std::uint32_t vb_bytes = 0u;
        if (has_draws) {
            vb_bytes = static_cast<std::uint32_t>(queued_verts.size() * sizeof(SdlGeVertex));
            if (ge_vb == nullptr || ge_vb_bytes < vb_bytes) {
                if (ge_vb != nullptr) SDL_ReleaseGPUBuffer(dev, ge_vb);
                SDL_GPUBufferCreateInfo bi{};
                bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
                bi.size = std::max(vb_bytes, 4u * 1024u * 1024u);
                ge_vb = SDL_CreateGPUBuffer(dev, &bi);
                ge_vb_bytes = bi.size;
            }
            if (ge_xfer == nullptr || ge_xfer_bytes < vb_bytes) {
                if (ge_xfer != nullptr) SDL_ReleaseGPUTransferBuffer(dev, ge_xfer);
                SDL_GPUTransferBufferCreateInfo ti{};
                ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
                ti.size = std::max(vb_bytes, 4u * 1024u * 1024u);
                ge_xfer = SDL_CreateGPUTransferBuffer(dev, &ti);
                ge_xfer_bytes = ti.size;
            }
            if (void *dst = SDL_MapGPUTransferBuffer(dev, ge_xfer, true)) {
                std::memcpy(dst, queued_verts.data(), vb_bytes);
                SDL_UnmapGPUTransferBuffer(dev, ge_xfer);
            }
        }

        // Single command buffer folds the prev-scene snapshot copy AND all queued GE draws (saves 60 submits/sec!).
        SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(dev);
        if (cb != nullptr) {
            if (need_copy || has_draws) {
                SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
                if (need_copy) {
                    SDL_GPUTextureLocation src_loc{copy_prev_src, 0, 0, 0, 0, 0};
                    SDL_GPUTextureLocation dst_loc{prev_scene_tex, 0, 0, 0, 0, 0};
                    SDL_CopyGPUTextureToTexture(cp, &src_loc, &dst_loc,
                        static_cast<Uint32>(copy_w), static_cast<Uint32>(copy_h), 1u, false);
                    have_prev_scene = true;
                }
                if (has_draws) {
                    SDL_GPUTransferBufferLocation src{ge_xfer, 0u};
                    SDL_GPUBufferRegion reg{ge_vb, 0u, vb_bytes};
                    SDL_UploadToGPUBuffer(cp, &src, &reg, true);
                }
                SDL_EndGPUCopyPass(cp);
            }

            std::size_t idx = 0u;
            while (has_draws && idx < queued_draws.size()) {
                const std::uint32_t target_addr = queued_draws[idx].target_addr;
                auto it = targets.find(target_addr);
                if (it == targets.end() || it->second.color == nullptr || it->second.mask == nullptr) {
                    ++idx;
                    continue;
                }
                VkRenderTarget &rt = it->second;
                SDL_GPUColorTargetInfo ci[2]{};
                ci[0].texture = rt.color;
                ci[0].load_op = rt.drawn_this_frame ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
                ci[0].clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
                ci[0].store_op = SDL_GPU_STOREOP_STORE;
                ci[1].texture = rt.mask;
                ci[1].load_op = rt.drawn_this_frame ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
                ci[1].clear_color = {0.0f, 0.0f, 0.0f, 0.0f};
                ci[1].store_op = SDL_GPU_STOREOP_STORE;

                SDL_GPUDepthStencilTargetInfo di{};
                di.texture = rt.depth;
                di.load_op = rt.drawn_this_frame ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
                di.clear_depth = 1.0f;
                di.store_op = SDL_GPU_STOREOP_STORE;
                di.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
                di.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

                rt.drawn_this_frame = true;
                SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, ci, 2u, &di);
                SDL_GPUViewport vp{0.0f, 0.0f, static_cast<float>(rt.w), static_cast<float>(rt.h), 0.0f, 1.0f};
                SDL_SetGPUViewport(rp, &vp);
                SDL_GPUBufferBinding vbb{ge_vb, 0u};
                SDL_BindGPUVertexBuffers(rp, 0u, &vbb, 1u);

                while (idx < queued_draws.size() && queued_draws[idx].target_addr == target_addr) {
                    const QueuedGeDraw &d = queued_draws[idx++];
                    SDL_GPUGraphicsPipeline *pipe = get_ge_pipeline(d);
                    if (pipe == nullptr) continue;
                    SDL_BindGPUGraphicsPipeline(rp, pipe);
                    SDL_SetGPUScissor(rp, &d.scissor);
                    SDL_SetGPUBlendConstants(rp, d.blend_const);
                    SDL_PushGPUVertexUniformData(cb, 0u, &d.ubo, sizeof(d.ubo));
                    SDL_PushGPUFragmentUniformData(cb, 0u, &d.ubo, sizeof(d.ubo));
                    SDL_GPUSampler *samp = d.use_linear
                        ? (d.clamp_uv ? samp_linear_clamp : samp_linear_wrap)
                        : (d.clamp_uv ? samp_nearest_clamp : samp_nearest_wrap);
                    SDL_GPUTextureSamplerBinding tb{d.tex != nullptr ? d.tex : white_tex, samp};
                    SDL_BindGPUFragmentSamplers(rp, 0u, &tb, 1u);
                    SDL_DrawGPUPrimitives(rp, d.vertex_count, 1u, d.vertex_offset, 0u);
                }
                SDL_EndGPURenderPass(rp);
            }
            SDL_SubmitGPUCommandBuffer(cb);
        }
        queued_draws.clear();
        queued_verts.clear();
    }
#endif
};

SdlGpuBackend::SdlGpuBackend() : impl_(new Impl()) {}

SdlGpuBackend::~SdlGpuBackend() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool SdlGpuBackend::active() const noexcept {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    return impl_ != nullptr && impl_->dev != nullptr;
#else
    return false;
#endif
}

bool SdlGpuBackend::initialize(SDL_Window *window, const std::string &game_title, const HwGpuSettings &settings,
    SdlGpuDriver driver) {
    shutdown();
    settings_ = settings;
    settings_.internal_scale = std::clamp(settings_.internal_scale, 1, 6);
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)window;
    (void)game_title;
    (void)driver;
    return false;
#else
    if (window == nullptr) return false;
    const bool d3d12 = driver == SdlGpuDriver::Direct3D12;
#if !defined(P2_HAS_D3D12_GPU)
    if (d3d12) return false;
#endif
    const char *driver_name = d3d12 ? "direct3d12" : "vulkan";
    const auto shader_format = d3d12 ? SDL_GPU_SHADERFORMAT_DXIL : SDL_GPU_SHADERFORMAT_SPIRV;
#if defined(P2_ANDROID_APP)
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, driver_name);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false);
    SDL_GPUDevice *dev = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
#else
    SDL_GPUDevice *dev = SDL_CreateGPUDevice(shader_format, false, driver_name);
#endif
    if (dev == nullptr) {
        std::cerr << "[" << driver_name << "] SDL_CreateGPUDevice failed: " << SDL_GetError() << '\n';
#if defined(P2_ANDROID_APP)
        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s SDL_CreateGPUDevice failed: %s", driver_name, SDL_GetError());
#endif
        return false;
    }
    if (!SDL_ClaimWindowForGPUDevice(dev, window)) {
        std::cerr << "[" << driver_name << "] SDL_ClaimWindowForGPUDevice failed: " << SDL_GetError() << '\n';
#if defined(P2_ANDROID_APP)
        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s SDL_ClaimWindowForGPUDevice failed: %s", driver_name, SDL_GetError());
#endif
        SDL_DestroyGPUDevice(dev);
        return false;
    }
    SDL_SetGPUSwapchainParameters(dev, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
        settings_.vsync ? SDL_GPU_PRESENTMODE_VSYNC : SDL_GPU_PRESENTMODE_IMMEDIATE);

    impl_->dev = dev;
    impl_->window = window;
    impl_->swap_format = SDL_GetGPUSwapchainTextureFormat(dev, window);
    int w = 960, h = 544;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    out_w_ = std::max(w, 1);
    out_h_ = std::max(h, 1);

    std::array<std::span<const std::byte>, 6> shaders{
        std::as_bytes(std::span{kGeVertSpv}), std::as_bytes(std::span{kGeFragSpv}),
        std::as_bytes(std::span{kPostVertSpv}), std::as_bytes(std::span{kPostFragSpv}),
        std::as_bytes(std::span{kUiVertSpv}), std::as_bytes(std::span{kUiFragSpv}),
    };
#if defined(P2_HAS_D3D12_GPU)
    if (d3d12) {
        shaders = {
            std::as_bytes(std::span{kGeVertDxil}), std::as_bytes(std::span{kGeFragDxil}),
            std::as_bytes(std::span{kPostVertDxil}), std::as_bytes(std::span{kPostFragDxil}),
            std::as_bytes(std::span{kUiVertDxil}), std::as_bytes(std::span{kUiFragDxil}),
        };
    }
#endif
    const auto make_shader = [&](std::span<const std::byte> code, SDL_GPUShaderStage stage,
                                 Uint32 samplers, Uint32 ubos) {
        SDL_GPUShaderCreateInfo sci{};
        sci.code = reinterpret_cast<const Uint8 *>(code.data());
        sci.code_size = code.size();
        sci.entrypoint = "main";
        sci.format = shader_format;
        sci.stage = stage;
        sci.num_samplers = samplers;
        sci.num_uniform_buffers = ubos;
        return SDL_CreateGPUShader(dev, &sci);
    };

    impl_->ge_vs = make_shader(shaders[0], SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    impl_->ge_ps = make_shader(shaders[1], SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    impl_->post_vs = make_shader(shaders[2], SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    impl_->post_ps = make_shader(shaders[3], SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 1);
    impl_->ui_vs = make_shader(shaders[4], SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    impl_->ui_ps = make_shader(shaders[5], SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);

    {
        std::span<const std::byte> comp_code = std::as_bytes(std::span{kFlowCompSpv});
#if defined(P2_HAS_D3D12_GPU)
        if (d3d12) comp_code = std::as_bytes(std::span{kFlowCompDxil});
#endif
        SDL_GPUComputePipelineCreateInfo cpi{};
        cpi.code = reinterpret_cast<const Uint8 *>(comp_code.data());
        cpi.code_size = comp_code.size();
        cpi.entrypoint = "main";
        cpi.format = shader_format;
        cpi.num_samplers = 4;
        cpi.num_readwrite_storage_textures = 1;
        cpi.num_uniform_buffers = 1;
        cpi.threadcount_x = 8;
        cpi.threadcount_y = 8;
        cpi.threadcount_z = 1;
        impl_->flow_cs = SDL_CreateGPUComputePipeline(dev, &cpi);
    }

    if (!impl_->ge_vs || !impl_->ge_ps || !impl_->post_vs || !impl_->post_ps || !impl_->ui_vs || !impl_->ui_ps) {
        std::cerr << "[" << driver_name << "] Shader creation failed: " << SDL_GetError() << '\n';
#if defined(P2_ANDROID_APP)
        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s Shader creation failed: %s", driver_name, SDL_GetError());
#endif
        shutdown();
        return false;
    }

    // Post-process pipeline (RGBA8 offscreen target so capture_backbuffer_rgba & swapchain blit always work cleanly).
    {
        SDL_GPUVertexBufferDescription vbd{0, sizeof(SdlPostVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute attrs[2] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(SdlPostVertex, x))},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(SdlPostVertex, u))},
        };
        SDL_GPUColorTargetDescription ct{};
        ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = impl_->post_vs;
        pi.fragment_shader = impl_->post_ps;
        pi.vertex_input_state = {&vbd, 1, attrs, 2};
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
#if defined(P2_ANDROID_APP)
        pi.rasterizer_state.enable_depth_clip = true;
#endif
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pi.target_info.color_target_descriptions = &ct;
        pi.target_info.num_color_targets = 1;
        impl_->post_pipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }

    // Overlay pipeline (alpha blended over RGBA8 offscreen target).
    {
        SDL_GPUVertexBufferDescription vbd{0, sizeof(SdlUiVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        SDL_GPUVertexAttribute attrs[3] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(SdlUiVertex, x))},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(SdlUiVertex, u))},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, static_cast<Uint32>(offsetof(SdlUiVertex, col))},
        };
        SDL_GPUColorTargetDescription ct{};
        ct.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ct.blend_state.enable_blend = true;
        ct.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        ct.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        ct.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        ct.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo pi{};
        pi.vertex_shader = impl_->ui_vs;
        pi.fragment_shader = impl_->ui_ps;
        pi.vertex_input_state = {&vbd, 1, attrs, 3};
        pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pi.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
#if defined(P2_ANDROID_APP)
        pi.rasterizer_state.enable_depth_clip = true;
#endif
        pi.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pi.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
        pi.target_info.color_target_descriptions = &ct;
        pi.target_info.num_color_targets = 1;
        impl_->ui_pipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
    }

    const auto make_sampler = [&](SDL_GPUFilter f, SDL_GPUSamplerAddressMode addr) {
        SDL_GPUSamplerCreateInfo sci{};
        sci.min_filter = f;
        sci.mag_filter = f;
        sci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sci.address_mode_u = addr;
        sci.address_mode_v = addr;
        sci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        return SDL_CreateGPUSampler(dev, &sci);
    };
    impl_->samp_nearest_wrap = make_sampler(SDL_GPU_FILTER_NEAREST, SDL_GPU_SAMPLERADDRESSMODE_REPEAT);
    impl_->samp_nearest_clamp = make_sampler(SDL_GPU_FILTER_NEAREST, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE);
    impl_->samp_linear_wrap = make_sampler(SDL_GPU_FILTER_LINEAR, SDL_GPU_SAMPLERADDRESSMODE_REPEAT);
    impl_->samp_linear_clamp = make_sampler(SDL_GPU_FILTER_LINEAR, SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE);

    const std::uint32_t white_px = 0xFFFFFFFFu;
    impl_->white_tex = impl_->upload_rgba_texture(&white_px, 1, 1);

    {
        SDL_GPUTextureCreateInfo mci{};
        mci.type = SDL_GPU_TEXTURETYPE_2D;
        mci.format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
        mci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        mci.width = 1u;
        mci.height = 1u;
        mci.layer_count_or_depth = 1u;
        mci.num_levels = 1u;
        mci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        impl_->zero_mask_tex = SDL_CreateGPUTexture(dev, &mci);
    }

    {
        std::vector<std::uint32_t> smaa_lut;
        generate_smaa_area_lut(smaa_lut);
        impl_->smaa_area_tex = impl_->upload_rgba_texture(smaa_lut.data(), kSmaaAreaLutW, kSmaaAreaLutH);
    }

    std::vector<std::uint32_t> font_atlas;
    build_overlay_font_atlas_rgba(kFont8x8, font_atlas);
    impl_->font_tex = impl_->upload_rgba_texture(font_atlas.data(), kOverlayFontAtlasW, kOverlayFontAtlasH);

    std::vector<std::uint32_t> black_edram(kNativeW * kNativeH, 0xFF000000u);
    impl_->edram_tex = impl_->upload_rgba_texture(black_edram.data(), static_cast<int>(kNativeW), static_cast<int>(kNativeH));

    SDL_GPUBufferCreateInfo pbi{SDL_GPU_BUFFERUSAGE_VERTEX, sizeof(SdlPostVertex) * 18u, 0};
    impl_->post_vb = SDL_CreateGPUBuffer(dev, &pbi);
    SDL_GPUTransferBufferCreateInfo pti{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, sizeof(SdlPostVertex) * 18u, 0};
    impl_->post_xfer = SDL_CreateGPUTransferBuffer(dev, &pti);
    if (!impl_->post_pipeline || !impl_->ui_pipeline || !impl_->post_vb || !impl_->post_xfer ||
        !impl_->samp_nearest_wrap || !impl_->samp_nearest_clamp || !impl_->samp_linear_wrap ||
        !impl_->samp_linear_clamp || !impl_->white_tex || !impl_->zero_mask_tex ||
        !impl_->smaa_area_tex || !impl_->font_tex || !impl_->edram_tex) {
        std::cerr << "[" << driver_name << "] Renderer resource creation failed: " << SDL_GetError() << '\n';
#if defined(P2_ANDROID_APP)
        SDL_LogError(SDL_LOG_CATEGORY_RENDER, "%s Renderer resource creation failed: %s", driver_name, SDL_GetError());
#endif
        shutdown();
        return false;
    }

    impl_->supports_mailbox = SDL_WindowSupportsGPUPresentMode(dev, window, SDL_GPU_PRESENTMODE_MAILBOX);
    impl_->supports_immediate = SDL_WindowSupportsGPUPresentMode(dev, window, SDL_GPU_PRESENTMODE_IMMEDIATE);
    impl_->cur_present_mode = impl_->pick_present_mode(true, settings_.vsync);
    SDL_SetGPUSwapchainParameters(dev, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, impl_->cur_present_mode);

    tex_pack_.initialize(game_title, settings.mods_dir);
    tex_pack_.set_enabled(settings_.hd_textures);
    std::cout << "[sdl-gpu] Driver: " << SDL_GetGPUDeviceDriver(dev) << '\n';
    return true;
#endif
}

void SdlGpuBackend::shutdown() {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    if (impl_ == nullptr || impl_->dev == nullptr) return;
    tex_pack_.shutdown();
    if (impl_->frame_cmd != nullptr) {
        SDL_SubmitGPUCommandBuffer(impl_->frame_cmd);
        impl_->frame_cmd = nullptr;
    }
    SDL_WaitForGPUIdle(impl_->dev);
    impl_->queued_draws.clear();
    impl_->queued_verts.clear();
    impl_->ui_verts.clear();
    impl_->xbrz_scratch.clear();
    impl_->destroy_textures();
    for (auto &[addr, rt] : impl_->targets) {
        (void)addr;
        if (rt.color != nullptr) SDL_ReleaseGPUTexture(impl_->dev, rt.color);
        if (rt.mask != nullptr) SDL_ReleaseGPUTexture(impl_->dev, rt.mask);
        if (rt.depth != nullptr) SDL_ReleaseGPUTexture(impl_->dev, rt.depth);
    }
    impl_->targets.clear();
    for (auto &[k, p] : impl_->ge_pipelines) {
        (void)k;
        if (p != nullptr) SDL_ReleaseGPUGraphicsPipeline(impl_->dev, p);
    }
    impl_->ge_pipelines.clear();
    if (impl_->post_pipeline != nullptr) { SDL_ReleaseGPUGraphicsPipeline(impl_->dev, impl_->post_pipeline); impl_->post_pipeline = nullptr; }
    if (impl_->ui_pipeline != nullptr) { SDL_ReleaseGPUGraphicsPipeline(impl_->dev, impl_->ui_pipeline); impl_->ui_pipeline = nullptr; }
    if (impl_->flow_cs != nullptr) { SDL_ReleaseGPUComputePipeline(impl_->dev, impl_->flow_cs); impl_->flow_cs = nullptr; }
    if (impl_->ge_vs != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->ge_vs); impl_->ge_vs = nullptr; }
    if (impl_->ge_ps != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->ge_ps); impl_->ge_ps = nullptr; }
    if (impl_->post_vs != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->post_vs); impl_->post_vs = nullptr; }
    if (impl_->post_ps != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->post_ps); impl_->post_ps = nullptr; }
    if (impl_->ui_vs != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->ui_vs); impl_->ui_vs = nullptr; }
    if (impl_->ui_ps != nullptr) { SDL_ReleaseGPUShader(impl_->dev, impl_->ui_ps); impl_->ui_ps = nullptr; }
    if (impl_->samp_nearest_wrap != nullptr) { SDL_ReleaseGPUSampler(impl_->dev, impl_->samp_nearest_wrap); impl_->samp_nearest_wrap = nullptr; }
    if (impl_->samp_nearest_clamp != nullptr) { SDL_ReleaseGPUSampler(impl_->dev, impl_->samp_nearest_clamp); impl_->samp_nearest_clamp = nullptr; }
    if (impl_->samp_linear_wrap != nullptr) { SDL_ReleaseGPUSampler(impl_->dev, impl_->samp_linear_wrap); impl_->samp_linear_wrap = nullptr; }
    if (impl_->samp_linear_clamp != nullptr) { SDL_ReleaseGPUSampler(impl_->dev, impl_->samp_linear_clamp); impl_->samp_linear_clamp = nullptr; }
    if (impl_->white_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->white_tex); impl_->white_tex = nullptr; }
    if (impl_->zero_mask_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->zero_mask_tex); impl_->zero_mask_tex = nullptr; }
    if (impl_->smaa_area_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->smaa_area_tex); impl_->smaa_area_tex = nullptr; }
    if (impl_->font_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->font_tex); impl_->font_tex = nullptr; }
    if (impl_->edram_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->edram_tex); impl_->edram_tex = nullptr; }
    if (impl_->prev_scene_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->prev_scene_tex); impl_->prev_scene_tex = nullptr; }
    if (impl_->flow_proxy_curr_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->flow_proxy_curr_tex); impl_->flow_proxy_curr_tex = nullptr; }
    if (impl_->flow_proxy_prev_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->flow_proxy_prev_tex); impl_->flow_proxy_prev_tex = nullptr; }
    for (SDL_GPUFence *&fn : impl_->frame_fences) {
        if (fn != nullptr) { SDL_ReleaseGPUFence(impl_->dev, fn); fn = nullptr; }
    }
    impl_->fence_idx = 0u;
    if (impl_->flow_coarse_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->flow_coarse_tex); impl_->flow_coarse_tex = nullptr; }
    if (impl_->flow_raw_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->flow_raw_tex); impl_->flow_raw_tex = nullptr; }
    if (impl_->flow_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->flow_tex); impl_->flow_tex = nullptr; }
    if (impl_->fg_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->fg_tex); impl_->fg_tex = nullptr; }
    if (impl_->aa_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->aa_tex); impl_->aa_tex = nullptr; }
    if (impl_->aa2_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->aa2_tex); impl_->aa2_tex = nullptr; }
    if (impl_->upscale_tex != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->upscale_tex); impl_->upscale_tex = nullptr; }
    if (impl_->present_offscreen != nullptr) { SDL_ReleaseGPUTexture(impl_->dev, impl_->present_offscreen); impl_->present_offscreen = nullptr; }
    if (impl_->ge_vb != nullptr) { SDL_ReleaseGPUBuffer(impl_->dev, impl_->ge_vb); impl_->ge_vb = nullptr; }
    if (impl_->post_vb != nullptr) { SDL_ReleaseGPUBuffer(impl_->dev, impl_->post_vb); impl_->post_vb = nullptr; }
    if (impl_->ui_vb != nullptr) { SDL_ReleaseGPUBuffer(impl_->dev, impl_->ui_vb); impl_->ui_vb = nullptr; }
    if (impl_->ge_xfer != nullptr) { SDL_ReleaseGPUTransferBuffer(impl_->dev, impl_->ge_xfer); impl_->ge_xfer = nullptr; }
    if (impl_->tex_xfer != nullptr) { SDL_ReleaseGPUTransferBuffer(impl_->dev, impl_->tex_xfer); impl_->tex_xfer = nullptr; }
    if (impl_->post_xfer != nullptr) { SDL_ReleaseGPUTransferBuffer(impl_->dev, impl_->post_xfer); impl_->post_xfer = nullptr; }
    if (impl_->ui_xfer != nullptr) { SDL_ReleaseGPUTransferBuffer(impl_->dev, impl_->ui_xfer); impl_->ui_xfer = nullptr; }
    if (impl_->window != nullptr) {
        SDL_ReleaseWindowFromGPUDevice(impl_->dev, impl_->window);
        impl_->window = nullptr;
    }
    SDL_DestroyGPUDevice(impl_->dev);
    impl_->dev = nullptr;
    impl_->active_scene_tex = nullptr;
    impl_->active_mask_tex = nullptr;
    impl_->active_scene_w = static_cast<int>(kNativeW);
    impl_->active_scene_h = static_cast<int>(kNativeH);
    impl_->prev_scene_w = 0;
    impl_->prev_scene_h = 0;
    impl_->flow_proxy_w = 0;
    impl_->flow_proxy_h = 0;
    impl_->flow_proxy_prev_w = 0;
    impl_->flow_proxy_prev_h = 0;
    impl_->flow_proxy_qual = -1;
    impl_->flow_proxy_prev_valid = false;
    impl_->flow_proxy_curr_fresh = false;
    impl_->flow_coarse_w = 0;
    impl_->flow_coarse_h = 0;
    impl_->flow_raw_w = 0;
    impl_->flow_raw_h = 0;
    impl_->flow_w = 0;
    impl_->flow_h = 0;
    impl_->fg_w = 0;
    impl_->fg_h = 0;
    impl_->aa_w = 0;
    impl_->aa_h = 0;
    impl_->aa2_w = 0;
    impl_->aa2_h = 0;
    impl_->upscale_w = 0;
    impl_->upscale_h = 0;
    impl_->present_offscreen_w = 0;
    impl_->present_offscreen_h = 0;
    impl_->have_prev_scene = false;
    impl_->flow_dirty = true;
    impl_->frame_swap_tex = nullptr;
    impl_->draw_serial = 0u;
    impl_->ge_vb_bytes = 0u;
    impl_->ui_vb_bytes = 0u;
    impl_->ge_xfer_bytes = 0u;
    impl_->tex_xfer_bytes = 0u;
    impl_->ui_xfer_bytes = 0u;
    impl_->supports_mailbox = false;
    impl_->supports_immediate = false;
    impl_->cur_present_mode = SDL_GPU_PRESENTMODE_VSYNC;
#endif
}

void SdlGpuBackend::update_settings(const HwGpuSettings &settings) {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    const bool tex_dirty = (settings_.xbrz_scale != settings.xbrz_scale) ||
                           (settings_.hd_textures != settings.hd_textures) ||
                           (settings_.prompt_style != settings.prompt_style);
    const bool vsync_dirty = (settings_.vsync != settings.vsync);
    const bool fgq_dirty = (settings_.fg_quality != settings.fg_quality);
    settings_ = settings;
    settings_.internal_scale = std::clamp(settings_.internal_scale, 1, 6);
    settings_.fg_quality = std::clamp(settings_.fg_quality, 0, 2);
    if (fgq_dirty && impl_ != nullptr) {
        impl_->flow_proxy_prev_valid = false;
        impl_->flow_proxy_curr_fresh = false;
        impl_->flow_dirty = true;
    }
    tex_pack_.set_enabled(settings_.hd_textures);
    if (active()) {
        if (tex_dirty) {
            impl_->flush_queued_ge_draws();
            SDL_WaitForGPUIdle(impl_->dev);
            impl_->destroy_textures();
        }
        if (vsync_dirty && impl_->window != nullptr) {
            const SDL_GPUPresentMode mode = impl_->pick_present_mode(true, settings_.vsync);
            if (mode != impl_->cur_present_mode) {
                impl_->cur_present_mode = mode;
                SDL_SetGPUSwapchainParameters(impl_->dev, impl_->window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
            }
        }
    }
#else
    settings_ = settings;
#endif
}

void SdlGpuBackend::on_window_resized() {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    if (!active() || impl_->window == nullptr) return;
    int w = 1, h = 1;
    SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
    out_w_ = std::max(w, 1);
    out_h_ = std::max(h, 1);
#endif
}

void SdlGpuBackend::apply_transfer(const psprecomp::GuestMemory &memory, const BlockTransfer &transfer) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)memory;
    (void)transfer;
#else
    (void)memory;
    if (!active() || transfer.width == 0u || transfer.height == 0u) return;
    const std::uint32_t src_addr = transfer.source & 0x1FFFFFFFu;
    const std::uint32_t dst_addr = transfer.destination & 0x1FFFFFFFu;
    auto sit = impl_->targets.find(src_addr);
    auto dit = impl_->targets.find(dst_addr);
    if (sit == impl_->targets.end() || dit == impl_->targets.end()) return;
    if (sit->second.color == nullptr || dit->second.color == nullptr || sit->second.w != dit->second.w || sit->second.h != dit->second.h) return;
    const int scale = settings_.internal_scale;
    const Uint32 sx = static_cast<Uint32>(transfer.source_x) * static_cast<Uint32>(scale);
    const Uint32 sy = static_cast<Uint32>(transfer.source_y) * static_cast<Uint32>(scale);
    const Uint32 dx = static_cast<Uint32>(transfer.destination_x) * static_cast<Uint32>(scale);
    const Uint32 dy = static_cast<Uint32>(transfer.destination_y) * static_cast<Uint32>(scale);
    const Uint32 cw = static_cast<Uint32>(transfer.width) * static_cast<Uint32>(scale);
    const Uint32 ch = static_cast<Uint32>(transfer.height) * static_cast<Uint32>(scale);
    if (sx + cw > static_cast<Uint32>(sit->second.w) || sy + ch > static_cast<Uint32>(sit->second.h) ||
        dx + cw > static_cast<Uint32>(dit->second.w) || dy + ch > static_cast<Uint32>(dit->second.h)) return;
    impl_->flush_queued_ge_draws();
    if (SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(impl_->dev)) {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
        SDL_GPUTextureLocation sl{sit->second.color, 0, 0, sx, sy, 0};
        SDL_GPUTextureLocation dl{dit->second.color, 0, 0, dx, dy, 0};
        SDL_CopyGPUTextureToTexture(cp, &sl, &dl, cw, ch, 1u, false);
        SDL_EndGPUCopyPass(cp);
        SDL_SubmitGPUCommandBuffer(cb);
        dit->second.drawn_this_frame = true;
    }
#endif
}

void SdlGpuBackend::apply_draw(const psprecomp::GuestMemory &memory, const DrawCall &call) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)memory;
    (void)call;
#else
    if (!active() || call.vertices.empty() || call.target.color_address == 0u) return;
    const int scale = settings_.internal_scale;
    if (impl_->get_or_create_target(call.target.color_address, scale) == nullptr) return;

    const CachedVkTexture *tex = (!call.clear_mode && call.texture.enabled)
        ? impl_->fetch_texture(memory, call.texture, tex_pack_, settings_)
        : nullptr;
    const bool has_tex = (tex != nullptr && tex->tex != nullptr);

    const std::array<float, 16> mvp = call.through
        ? std::array<float, 16>{}
        : mul_mat4(call.projection, mul_mat4(call.view, call.world));

    const auto xform_vert = [&](const Vertex &src) -> SdlGeVertex {
        SdlGeVertex v{};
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

    const std::uint32_t vtx_start = static_cast<std::uint32_t>(impl_->queued_verts.size());
    const std::size_t count = call.indices.empty() ? call.vertices.size() : call.indices.size();
    const auto get_src_vtx = [&](std::size_t idx) -> const Vertex & {
        const std::size_t vi = call.indices.empty() ? idx : call.indices[idx];
        return call.vertices[std::min(vi, call.vertices.size() - 1u)];
    };

    const auto emit = [&](const auto &v) { impl_->queued_verts.push_back(v); };
    const bool thick_lines = settings_.internal_scale > 1;
    const bool is_line_or_point = call.primitive == PrimitiveType::Lines ||
        call.primitive == PrimitiveType::LineStrip || call.primitive == PrimitiveType::Points;

    SDL_GPUPrimitiveType topo = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    switch (call.primitive) {
    case PrimitiveType::Triangles:
        for (std::size_t i = 0; i + 2u < count; i += 3u) {
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i)));
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i + 2u)));
        }
        break;
    case PrimitiveType::TriangleStrip:
        for (std::size_t i = 0; i + 2u < count; ++i) {
            impl_->queued_verts.push_back(xform_vert(get_src_vtx((i & 1u) ? (i + 1u) : i)));
            impl_->queued_verts.push_back(xform_vert(get_src_vtx((i & 1u) ? i : (i + 1u))));
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i + 2u)));
        }
        break;
    case PrimitiveType::TriangleFan:
        if (count >= 3u) {
            const SdlGeVertex v0 = xform_vert(get_src_vtx(0u));
            for (std::size_t i = 1u; i + 1u < count; ++i) {
                impl_->queued_verts.push_back(v0);
                impl_->queued_verts.push_back(xform_vert(get_src_vtx(i)));
                impl_->queued_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
            }
        }
        break;
    case PrimitiveType::Sprites:
        for (std::size_t i = 0; i + 1u < count; i += 2u) {
            const SdlGeVertex a = xform_vert(get_src_vtx(i));
            const SdlGeVertex b = xform_vert(get_src_vtx(i + 1u));
            SdlGeVertex tl{a.x, a.y, b.z, b.w, a.u, a.v, b.col};
            SdlGeVertex tr{b.x, a.y, b.z, b.w, b.u, a.v, b.col};
            SdlGeVertex bl{a.x, b.y, b.z, b.w, a.u, b.v, b.col};
            SdlGeVertex br{b.x, b.y, b.z, b.w, b.u, b.v, b.col};
            impl_->queued_verts.push_back(tl); impl_->queued_verts.push_back(tr); impl_->queued_verts.push_back(bl);
            impl_->queued_verts.push_back(tr); impl_->queued_verts.push_back(br); impl_->queued_verts.push_back(bl);
        }
        break;
    case PrimitiveType::Lines:
        if (thick_lines) {
            for (std::size_t i = 0; i + 1u < count; i += 2u)
                emit_line_quad(xform_vert(get_src_vtx(i)), xform_vert(get_src_vtx(i + 1u)), call.through, emit);
            break;
        }
        topo = SDL_GPU_PRIMITIVETYPE_LINELIST;
        for (std::size_t i = 0; i + 1u < count; i += 2u) {
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i)));
            impl_->queued_verts.push_back(xform_vert(get_src_vtx(i + 1u)));
        }
        break;
    case PrimitiveType::LineStrip:
        if (thick_lines) {
            for (std::size_t i = 0; i + 1u < count; ++i)
                emit_line_quad(xform_vert(get_src_vtx(i)), xform_vert(get_src_vtx(i + 1u)), call.through, emit);
            break;
        }
        topo = SDL_GPU_PRIMITIVETYPE_LINESTRIP;
        for (std::size_t i = 0; i < count; ++i) impl_->queued_verts.push_back(xform_vert(get_src_vtx(i)));
        break;
    case PrimitiveType::Points:
        if (thick_lines) {
            for (std::size_t i = 0; i < count; ++i) emit_point_quad(xform_vert(get_src_vtx(i)), emit);
            break;
        }
        topo = SDL_GPU_PRIMITIVETYPE_POINTLIST;
        for (std::size_t i = 0; i < count; ++i) impl_->queued_verts.push_back(xform_vert(get_src_vtx(i)));
        break;
    }

    const std::uint32_t vtx_count = static_cast<std::uint32_t>(impl_->queued_verts.size()) - vtx_start;
    if (vtx_count == 0u) return;

    QueuedGeDraw d{};
    d.target_addr = call.target.color_address & 0x1FFFFFFFu;
    d.vertex_offset = vtx_start;
    d.vertex_count = vtx_count;
    d.topo = topo;
    const bool can_cull = !call.clear_mode && !call.through && call.culling_enabled &&
                          call.primitive != PrimitiveType::Sprites && !is_line_or_point;
    d.cull = can_cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    d.front_face = call.cull_clockwise ? SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE : SDL_GPU_FRONTFACE_CLOCKWISE;
    d.depth_test = !call.clear_mode && call.depth.test_enabled;
    d.depth_write = call.clear_mode ? ((call.clear_flags & 4u) != 0u) : call.depth.write_enabled;
    d.depth_func = map_vk_depth_func(call.clear_mode ? 1u : call.depth.function);
    d.blend_enabled = !call.clear_mode && call.blend.enabled;
    const HostBlend blend = host_blend(call.blend);
    d.src_factor = blend.source_factor;
    d.dst_factor = blend.destination_factor;
    d.blend_eq = call.blend.equation;
    if (d.blend_enabled) {
        const std::uint32_t fx = (call.blend.source_factor == 10u) ? call.blend.fixed_source : call.blend.fixed_destination;
        d.blend_const = {
            static_cast<float>(fx & 0xFFu) / 255.0f,
            static_cast<float>((fx >> 8u) & 0xFFu) / 255.0f,
            static_cast<float>((fx >> 16u) & 0xFFu) / 255.0f,
            1.0f};
    }

    const int sx1 = static_cast<int>(std::clamp<std::uint32_t>(call.viewport.scissor_x1, 0u, kNativeW - 1u)) * scale;
    const int sy1 = static_cast<int>(std::clamp<std::uint32_t>(call.viewport.scissor_y1, 0u, kNativeH - 1u)) * scale;
    const int sx2 = static_cast<int>(std::clamp<std::uint32_t>(call.viewport.scissor_x2 + 1u, 1u, kNativeW)) * scale;
    const int sy2 = static_cast<int>(std::clamp<std::uint32_t>(call.viewport.scissor_y2 + 1u, 1u, kNativeH)) * scale;
    d.scissor = {sx1, sy1, std::max(1, sx2 - sx1), std::max(1, sy2 - sy1)};
    d.tex = has_tex ? tex->tex : nullptr;
    d.use_linear = has_tex && (settings_.texture_filter != 0) &&
                   (call.texture.mag_filter != 0u || call.texture.min_filter != 0u || tex->gpu_w != tex->orig_w);
    d.clamp_uv = (call.texture.wrap_s != 0u && call.texture.wrap_t != 0u);
    d.ubo.flags0[0] = has_tex ? 1u : 0u;
    d.ubo.flags0[1] = call.texture.function;
    d.ubo.flags0[2] = call.texture.alpha_from_texture ? 1u : 0u;
    d.ubo.flags0[3] = call.clear_mode ? 1u : 0u;
    d.ubo.flags1[0] = call.alpha_test.enabled ? 1u : 0u;
    d.ubo.flags1[1] = call.alpha_test.function;
    d.ubo.flags1[2] = call.alpha_test.reference;
    d.ubo.flags1[3] = call.alpha_test.mask;
    d.ubo.flags2[0] = static_cast<std::uint32_t>(blend.source_scale);
    d.ubo.flags2[1] = blend.double_alpha ? 1u : 0u;
    const bool is_video_quad = has_tex && call.texture.width >= 480u && call.texture.height >= 240u &&
                               call.texture.format == TextureFormat::Rgba8888;
    bool is_fullscreen_through = false;
    const bool is_rt_src = has_tex && impl_->targets.contains(call.texture.address & 0x1FFFFFFFu);
    if (!call.clear_mode && call.through && has_tex && !is_video_quad && !is_rt_src && !call.vertices.empty()) {
        float min_x = call.vertices[0].position[0], max_x = min_x;
        float min_y = call.vertices[0].position[1], max_y = min_y;
        bool all_black = (call.texture.function == 0u);
        for (const auto &vt : call.vertices) {
            min_x = std::min(min_x, vt.position[0]);
            max_x = std::max(max_x, vt.position[0]);
            min_y = std::min(min_y, vt.position[1]);
            max_y = std::max(max_y, vt.position[1]);
            if ((vt.color & 0x00FFFFFFu) != 0u) all_black = false;
        }
        const float bw = max_x - min_x;
        const float bh = max_y - min_y;
        is_fullscreen_through = (bw >= 400.0f && bh >= 220.0f) || (bh >= 240.0f) || (bw >= 440.0f) ||
                                (all_black && bw >= 200.0f && bh >= 110.0f);
    }
    d.ubo.flags2[2] = (!call.clear_mode && call.through && has_tex && !is_video_quad && !is_rt_src && !is_fullscreen_through) ? 1u : 0u;
    if (has_tex) {
        if (call.through) {
            d.ubo.tex_xform[0] = 1.0f / static_cast<float>(std::max(1, tex->orig_w));
            d.ubo.tex_xform[1] = 1.0f / static_cast<float>(std::max(1, tex->orig_h));
        } else {
            d.ubo.tex_xform[0] = call.texture.scale_u;
            d.ubo.tex_xform[1] = call.texture.scale_v;
            d.ubo.tex_xform[2] = call.texture.offset_u;
            d.ubo.tex_xform[3] = call.texture.offset_v;
        }
    }
    impl_->queued_draws.push_back(d);
#endif
}

void SdlGpuBackend::begin_display_frame(std::uint32_t fb_addr,
    const std::function<const std::uint32_t*()> &fallback) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)fb_addr; (void)fallback;
#else
    if (!active()) return;

    SDL_GPUTexture *copy_src = nullptr;
    int copy_w = 0, copy_h = 0;
    if (impl_->active_scene_tex != nullptr && impl_->active_scene_w > 0 && impl_->active_scene_h > 0) {
        if (impl_->prev_scene_tex == nullptr || impl_->prev_scene_w != impl_->active_scene_w ||
            impl_->prev_scene_h != impl_->active_scene_h) {
            if (impl_->prev_scene_tex != nullptr) SDL_ReleaseGPUTexture(impl_->dev, impl_->prev_scene_tex);
            SDL_GPUTextureCreateInfo ci{};
            ci.type = SDL_GPU_TEXTURETYPE_2D;
            ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            ci.width = static_cast<Uint32>(impl_->active_scene_w);
            ci.height = static_cast<Uint32>(impl_->active_scene_h);
            ci.layer_count_or_depth = 1u;
            ci.num_levels = 1u;
            ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
            impl_->prev_scene_tex = SDL_CreateGPUTexture(impl_->dev, &ci);
            impl_->prev_scene_w = impl_->active_scene_w;
            impl_->prev_scene_h = impl_->active_scene_h;
        }
        copy_src = impl_->active_scene_tex;
        copy_w = impl_->active_scene_w;
        copy_h = impl_->active_scene_h;
    }

    // Fold the previous-frame snapshot copy into the same command buffer as queued GE draws!
    impl_->flush_queued_ge_draws(copy_src, copy_w, copy_h);
    const std::uint32_t norm = fb_addr & 0x1FFFFFFFu;
    auto it = impl_->targets.find(norm);
    if (it != impl_->targets.end() && it->second.drawn_this_frame && it->second.color != nullptr) {
        impl_->active_scene_tex = it->second.color;
        impl_->active_mask_tex = it->second.mask;
        impl_->active_scene_w = it->second.w;
        impl_->active_scene_h = it->second.h;
    } else if (impl_->edram_tex != nullptr) {
        (void)impl_->update_rgba_texture(impl_->edram_tex, fallback(), static_cast<int>(kNativeW), static_cast<int>(kNativeH));
        impl_->active_scene_tex = impl_->edram_tex;
        impl_->active_mask_tex = impl_->zero_mask_tex;
        impl_->active_scene_w = static_cast<int>(kNativeW);
        impl_->active_scene_h = static_cast<int>(kNativeH);
    }

    for (auto &[addr, rt] : impl_->targets) {
        (void)addr;
        rt.drawn_this_frame = false;
    }
    // Rotate compact L2-resident optical flow proxy only when current proxy was generated last guest frame.
    if (impl_->flow_proxy_curr_fresh &&
        impl_->flow_proxy_curr_tex != nullptr && impl_->flow_proxy_prev_tex != nullptr &&
        impl_->flow_proxy_w > 0 && impl_->flow_proxy_h > 0) {
        std::swap(impl_->flow_proxy_curr_tex, impl_->flow_proxy_prev_tex);
        std::swap(impl_->flow_proxy_w, impl_->flow_proxy_prev_w);
        std::swap(impl_->flow_proxy_h, impl_->flow_proxy_prev_h);
        impl_->flow_proxy_prev_valid = true;
    } else {
        impl_->flow_proxy_prev_valid = false;
    }
    impl_->flow_proxy_curr_fresh = false;
    impl_->flow_dirty = true;
#endif
}

void SdlGpuBackend::render_scene_pass(float interp_t, int frame_gen_mode) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)interp_t; (void)frame_gen_mode;
#else
    if (!active() || impl_->window == nullptr) return;
    on_window_resized();

    if (impl_->present_offscreen == nullptr || impl_->present_offscreen_w != out_w_ || impl_->present_offscreen_h != out_h_) {
        if (impl_->present_offscreen != nullptr) SDL_ReleaseGPUTexture(impl_->dev, impl_->present_offscreen);
        SDL_GPUTextureCreateInfo ci{};
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = static_cast<Uint32>(out_w_);
        ci.height = static_cast<Uint32>(out_h_);
        ci.layer_count_or_depth = 1u;
        ci.num_levels = 1u;
        ci.sample_count = SDL_GPU_SAMPLECOUNT_1;
        impl_->present_offscreen = SDL_CreateGPUTexture(impl_->dev, &ci);
        impl_->present_offscreen_w = out_w_;
        impl_->present_offscreen_h = out_h_;
    }

    impl_->frame_cmd = SDL_AcquireGPUCommandBuffer(impl_->dev);
    if (impl_->frame_cmd == nullptr) return;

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
    const bool is_cropped = (u0 > 0.001f || v0 > 0.001f || u1 < 0.999f || v1 < 0.999f);
    const bool down_first = (settings_.texture_filter >= 2) && !is_cropped && (dst_iw < src_w || dst_ih < src_h);
    const int work_w = down_first ? dst_iw : src_w;
    const int work_h = down_first ? dst_ih : src_h;
    const float sharp = (settings_.texture_filter == 3) ? 0.85f : (settings_.texture_filter == 4 ? 0.60f : 0.45f);
    const float effective_t = (frame_gen_mode != 0 && impl_->have_prev_scene && impl_->prev_scene_w == src_w &&
                               impl_->prev_scene_h == src_h)
        ? std::clamp(interp_t, 0.0f, 1.0f) : 1.0f;
    const bool is_interp = effective_t < 0.999f || settings_.fg_debug != 0;
    const bool need_fg_pass = (impl_->active_scene_tex != nullptr) && is_interp &&
                              impl_->ensure_post_tex(impl_->fg_tex, impl_->fg_w, impl_->fg_h, work_w, work_h);
    const int active_aa = (settings_.shader_preset == 1 && settings_.aa_mode == 0) ? 1 : settings_.aa_mode;
    const bool need_aa_pass = (impl_->active_scene_tex != nullptr) &&
                              (active_aa > 0) &&
                              impl_->ensure_post_tex(impl_->aa_tex, impl_->aa_w, impl_->aa_h, work_w, work_h);
    const bool need_aa2_pass = need_aa_pass && (active_aa == 7) &&
                               impl_->ensure_post_tex(impl_->aa2_tex, impl_->aa2_w, impl_->aa2_h, work_w, work_h);
    const bool need_down_pre = down_first && !need_fg_pass &&
                               impl_->ensure_post_tex(impl_->upscale_tex, impl_->upscale_w, impl_->upscale_h, work_w, work_h);
    const bool need_upscale_pass = !down_first && (impl_->active_scene_tex != nullptr) &&
                                   (settings_.texture_filter >= 2) &&
                                   (dst_iw != src_w || dst_ih != src_h) &&
                                   impl_->ensure_post_tex(impl_->upscale_tex, impl_->upscale_w, impl_->upscale_h, dst_iw, dst_ih);

    const float x0 = (dst_x / static_cast<float>(out_w_)) * 2.0f - 1.0f;
    const float x1 = ((dst_x + dst_w) / static_cast<float>(out_w_)) * 2.0f - 1.0f;
    const float y0 = 1.0f - (dst_y / static_cast<float>(out_h_)) * 2.0f;
    const float y1 = 1.0f - ((dst_y + dst_h) / static_cast<float>(out_h_)) * 2.0f;
    const float fu0 = need_upscale_pass ? 0.0f : u0;
    const float fv0 = need_upscale_pass ? 0.0f : v0;
    const float fu1 = need_upscale_pass ? 1.0f : u1;
    const float fv1 = need_upscale_pass ? 1.0f : v1;
    const SdlPostVertex quads[18] = {
        {-1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
        { 1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 0.0f, 1.0f},
        {-1.0f, 1.0f, u0, v0}, {1.0f, 1.0f, u1, v0}, {-1.0f, -1.0f, u0, v1},
        { 1.0f, 1.0f, u1, v0}, {1.0f, -1.0f, u1, v1}, {-1.0f, -1.0f, u0, v1},
        {x0, y0, fu0, fv0}, {x1, y0, fu1, fv0}, {x0, y1, fu0, fv1},
        {x1, y0, fu1, fv0}, {x1, y1, fu1, fv1}, {x0, y1, fu0, fv1},
    };
    if (impl_->post_xfer == nullptr) {
        SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, sizeof(quads), 0};
        impl_->post_xfer = SDL_CreateGPUTransferBuffer(impl_->dev, &tb);
    }
    if (impl_->post_xfer != nullptr) {
        if (void *p = SDL_MapGPUTransferBuffer(impl_->dev, impl_->post_xfer, true)) {
            std::memcpy(p, quads, sizeof(quads));
            SDL_UnmapGPUTransferBuffer(impl_->dev, impl_->post_xfer);
            SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(impl_->frame_cmd);
            SDL_GPUTransferBufferLocation loc{impl_->post_xfer, 0};
            SDL_GPUBufferRegion reg{impl_->post_vb, 0, sizeof(quads)};
            SDL_UploadToGPUBuffer(cp, &loc, &reg, true);
            SDL_EndGPUCopyPass(cp);
        }
    }

    SDL_GPUTexture *mask_tex = (impl_->active_mask_tex != nullptr) ? impl_->active_mask_tex : impl_->zero_mask_tex;
    const auto run_pass = [&](SDL_GPUTexture *target, int vp_w, int vp_h, bool clear_target,
                              Uint32 first_vertex, SDL_GPUTexture *tex0, SDL_GPUTexture *tex1,
                              SDL_GPUTexture *tex2, SDL_GPUSampler *samp, const SdlPostConstants &pc) {
        SDL_GPUColorTargetInfo ci{};
        ci.texture = target;
        ci.load_op = clear_target ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_DONT_CARE;
        ci.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
        ci.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(impl_->frame_cmd, &ci, 1u, nullptr);
        if (rp == nullptr) return;
        SDL_GPUViewport vp{0.0f, 0.0f, static_cast<float>(vp_w), static_cast<float>(vp_h), 0.0f, 1.0f};
        SDL_SetGPUViewport(rp, &vp);
        SDL_BindGPUGraphicsPipeline(rp, impl_->post_pipeline);
        SDL_GPUBufferBinding vbb{impl_->post_vb, first_vertex * static_cast<Uint32>(sizeof(SdlPostVertex))};
        SDL_BindGPUVertexBuffers(rp, 0u, &vbb, 1u);
        SDL_PushGPUFragmentUniformData(impl_->frame_cmd, 0u, &pc, sizeof(pc));
        SDL_GPUTextureSamplerBinding binds[5] = {
            {tex0, samp},
            {tex1 != nullptr ? tex1 : tex0, samp},
            {tex2 != nullptr ? tex2 : tex0, tex2 != nullptr ? impl_->samp_linear_clamp : samp},
            {mask_tex, impl_->samp_nearest_clamp},
            {impl_->smaa_area_tex, impl_->samp_linear_clamp},
        };
        SDL_BindGPUFragmentSamplers(rp, 0u, binds, 5u);
        SDL_DrawGPUPrimitives(rp, 6u, 1u, 0u, 0u);
        SDL_EndGPURenderPass(rp);
    };

    if (impl_->active_scene_tex == nullptr) {
        SDL_GPUColorTargetInfo ci{};
        ci.texture = impl_->present_offscreen;
        ci.load_op = SDL_GPU_LOADOP_CLEAR;
        ci.clear_color = {0.0f, 0.0f, 0.0f, 1.0f};
        ci.store_op = SDL_GPU_STOREOP_STORE;
        if (SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(impl_->frame_cmd, &ci, 1u, nullptr)) {
            SDL_EndGPURenderPass(rp);
        }
        return;
    }

    SDL_GPUTexture *stage_tex = impl_->active_scene_tex;
    int stage_w = src_w;
    int stage_h = src_h;

    const float max_mv_uv = 0.08f;
    const float aa_active_f = (active_aa > 0) ? 1.0f : 0.0f;
    const float internal_scale_f = static_cast<float>(settings_.internal_scale);
    const float rcas_override_f = (settings_.rcas_sharpness >= 0) ? (static_cast<float>(settings_.rcas_sharpness) / 100.0f) : -1.0f;
    const float aa_strength_f = std::clamp(static_cast<float>(settings_.aa_strength) / 100.0f, 0.5f, 1.5f);
    const float ui_protect_f = settings_.ui_mask_protect ? 1.0f : 0.0f;
    const float fg_debug_f = static_cast<float>(std::clamp(settings_.fg_debug, 0, 2));
    const float work_scale_f = std::max(1.0f, static_cast<float>(work_w) / 480.0f);
    const float fg_qual_f = static_cast<float>(std::clamp(settings_.fg_quality, 0, 2));
    const auto fill_extra = [&](SdlPostConstants &c) {
        c.aa_info[0] = work_scale_f;
        c.aa_info[1] = aa_active_f;
        c.aa_info[2] = max_mv_uv;
        c.extra_info[0] = rcas_override_f;
        c.extra_info[1] = aa_strength_f;
        c.extra_info[2] = ui_protect_f;
        c.extra_info[3] = fg_debug_f;
    };

    if (need_fg_pass) {
        SDL_GPUTexture *flow_for_fg = impl_->active_scene_tex;
        int effective_fg_mode = frame_gen_mode;
        if ((frame_gen_mode == 1 || settings_.fg_debug == 1) && impl_->have_prev_scene) {
            const int qual = std::clamp(settings_.fg_quality, 0, 2);
            const int proxy_div = (qual == 0) ? 8 : 4;
            const int proxy_w = std::max(120, src_w / proxy_div);
            const int proxy_h = std::max(68, src_h / proxy_div);
            const int coarse_w = std::max(30, src_w / 16);
            const int coarse_h = std::max(17, src_h / 16);
            const int fine_w = std::max(60, src_w / 8);
            const int fine_h = std::max(34, src_h / 8);
            const bool proxy_resized = (impl_->flow_proxy_w != proxy_w || impl_->flow_proxy_h != proxy_h ||
                                        impl_->flow_proxy_prev_w != proxy_w || impl_->flow_proxy_prev_h != proxy_h ||
                                        impl_->flow_proxy_qual != qual);
            const bool flow_resized = proxy_resized ||
                                      (impl_->flow_coarse_w != coarse_w || impl_->flow_coarse_h != coarse_h ||
                                       impl_->flow_raw_w != fine_w || impl_->flow_raw_h != fine_h ||
                                       impl_->flow_w != fine_w || impl_->flow_h != fine_h);
            const bool use_cs = (impl_->flow_cs != nullptr);
            const bool flow_ok =
                (!use_cs || (impl_->ensure_post_tex(impl_->flow_proxy_curr_tex, impl_->flow_proxy_w, impl_->flow_proxy_h, proxy_w, proxy_h, true) &&
                             impl_->ensure_post_tex(impl_->flow_proxy_prev_tex, impl_->flow_proxy_prev_w, impl_->flow_proxy_prev_h, proxy_w, proxy_h, true))) &&
                impl_->ensure_post_tex(impl_->flow_coarse_tex, impl_->flow_coarse_w, impl_->flow_coarse_h, coarse_w, coarse_h, use_cs) &&
                impl_->ensure_post_tex(impl_->flow_raw_tex, impl_->flow_raw_w, impl_->flow_raw_h, fine_w, fine_h, use_cs) &&
                impl_->ensure_post_tex(impl_->flow_tex, impl_->flow_w, impl_->flow_h, fine_w, fine_h, use_cs);
            if (proxy_resized) {
                impl_->flow_proxy_prev_valid = false;
                impl_->flow_proxy_curr_fresh = false;
                impl_->flow_proxy_qual = qual;
            }
            if (flow_ok) {
                if (impl_->flow_dirty || flow_resized) {
                    if (use_cs) {
                        const auto dispatch_flow = [&](SDL_GPUTexture *out_t, int ow, int oh, int sw, int sh, int mode,
                                                       SDL_GPUTexture *c_t, SDL_GPUTexture *p_t, SDL_GPUTexture *aux_t) {
                            SDL_GPUStorageTextureReadWriteBinding rw{};
                            rw.texture = out_t;
                            rw.cycle = true;
                            SDL_GPUComputePass *cp = SDL_BeginGPUComputePass(impl_->frame_cmd, &rw, 1u, nullptr, 0u);
                            if (cp == nullptr) return;
                            SDL_BindGPUComputePipeline(cp, impl_->flow_cs);
                            SDL_GPUTextureSamplerBinding sbs[4] = {
                                {c_t, impl_->samp_linear_clamp},
                                {p_t, impl_->samp_linear_clamp},
                                {aux_t, impl_->samp_linear_clamp},
                                {mask_tex, impl_->samp_nearest_clamp},
                            };
                            SDL_BindGPUComputeSamplers(cp, 0u, sbs, 4u);
                            SdlFlowConstants fc{};
                            fc.src_info[0] = 1.0f / static_cast<float>(sw);
                            fc.src_info[1] = 1.0f / static_cast<float>(sh);
                            fc.src_info[2] = static_cast<float>(sw);
                            fc.src_info[3] = static_cast<float>(sh);
                            fc.out_info[0] = static_cast<float>(ow);
                            fc.out_info[1] = static_cast<float>(oh);
                            fc.out_info[2] = static_cast<float>(mode);
                            fc.out_info[3] = max_mv_uv;
                            fc.extra_info[0] = ui_protect_f;
                            fc.extra_info[1] = fg_qual_f;
                            SDL_PushGPUComputeUniformData(impl_->frame_cmd, 0u, &fc, sizeof(fc));
                            SDL_DispatchGPUCompute(cp, static_cast<Uint32>((ow + 7) / 8), static_cast<Uint32>((oh + 7) / 8), 1u);
                            SDL_EndGPUComputePass(cp);
                        };
                        if (!impl_->flow_proxy_prev_valid) {
                            dispatch_flow(impl_->flow_proxy_prev_tex, proxy_w, proxy_h, src_w, src_h, 3,
                                impl_->prev_scene_tex, impl_->prev_scene_tex, impl_->prev_scene_tex);
                            impl_->flow_proxy_prev_valid = true;
                        }
                        dispatch_flow(impl_->flow_proxy_curr_tex, proxy_w, proxy_h, src_w, src_h, 3,
                            stage_tex, stage_tex, impl_->prev_scene_tex);
                        impl_->flow_proxy_curr_fresh = true;
                        dispatch_flow(impl_->flow_coarse_tex, coarse_w, coarse_h, proxy_w, proxy_h, 0,
                            impl_->flow_proxy_curr_tex, impl_->flow_proxy_prev_tex, impl_->flow_proxy_prev_tex);
                        dispatch_flow(impl_->flow_raw_tex, fine_w, fine_h, proxy_w, proxy_h, 1,
                            impl_->flow_proxy_curr_tex, impl_->flow_proxy_prev_tex, impl_->flow_coarse_tex);
                        dispatch_flow(impl_->flow_tex, fine_w, fine_h, proxy_w, proxy_h, 2,
                            impl_->flow_proxy_curr_tex, impl_->flow_proxy_prev_tex, impl_->flow_raw_tex);
                    } else {
                        SdlPostConstants fc{};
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
                        fill_extra(fc);
                        run_pass(impl_->flow_coarse_tex, coarse_w, coarse_h, false, 0u,
                            stage_tex, impl_->prev_scene_tex, impl_->prev_scene_tex, impl_->samp_linear_clamp, fc);

                        fc.out_info[0] = static_cast<float>(fine_w);
                        fc.out_info[1] = static_cast<float>(fine_h);
                        fc.fsr_info[2] = 5.0f;
                        run_pass(impl_->flow_raw_tex, fine_w, fine_h, false, 0u,
                            stage_tex, impl_->prev_scene_tex, impl_->flow_coarse_tex, impl_->samp_linear_clamp, fc);

                        fc.fsr_info[2] = 6.0f;
                        run_pass(impl_->flow_tex, fine_w, fine_h, false, 0u,
                            stage_tex, impl_->prev_scene_tex, impl_->flow_raw_tex, impl_->samp_linear_clamp, fc);
                    }
                    impl_->flow_dirty = false;
                }
                flow_for_fg = impl_->flow_tex;
            } else {
                effective_fg_mode = 2; // Fallback cleanly to blend if flow allocation failed.
            }
        }

        SdlPostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(src_w);
        pc.src_info[1] = 1.0f / static_cast<float>(src_h);
        pc.src_info[2] = static_cast<float>(src_w);
        pc.src_info[3] = static_cast<float>(src_h);
        pc.out_info[0] = static_cast<float>(work_w);
        pc.out_info[1] = static_cast<float>(work_h);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = effective_t;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = static_cast<float>(effective_fg_mode);
        pc.fsr_info[2] = 3.0f;
        pc.fsr_info[3] = sharp;
        fill_extra(pc);
        run_pass(impl_->fg_tex, work_w, work_h, false, 0u,
            stage_tex, impl_->prev_scene_tex != nullptr ? impl_->prev_scene_tex : stage_tex,
            flow_for_fg, impl_->samp_linear_clamp, pc);
        stage_tex = impl_->fg_tex;
        stage_w = work_w;
        stage_h = work_h;
    } else if (need_down_pre) {
        SdlPostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(stage_w);
        pc.src_info[1] = 1.0f / static_cast<float>(stage_h);
        pc.src_info[2] = static_cast<float>(stage_w);
        pc.src_info[3] = static_cast<float>(stage_h);
        pc.out_info[0] = static_cast<float>(work_w);
        pc.out_info[1] = static_cast<float>(work_h);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = 1.0f;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = 0.0f;
        pc.fsr_info[2] = 1.0f;
        pc.fsr_info[3] = sharp;
        fill_extra(pc);
        run_pass(impl_->upscale_tex, work_w, work_h, false, 0u,
            stage_tex, stage_tex, nullptr, impl_->samp_linear_clamp, pc);
        stage_tex = impl_->upscale_tex;
        stage_w = work_w;
        stage_h = work_h;
    }

    if (need_aa_pass) {
        SdlPostConstants pc{};
        pc.src_info[0] = 1.0f / static_cast<float>(stage_w);
        pc.src_info[1] = 1.0f / static_cast<float>(stage_h);
        pc.src_info[2] = static_cast<float>(stage_w);
        pc.src_info[3] = static_cast<float>(stage_h);
        pc.out_info[0] = static_cast<float>(stage_w);
        pc.out_info[1] = static_cast<float>(stage_h);
        pc.out_info[2] = static_cast<float>(settings_.shader_preset);
        pc.out_info[3] = 1.0f;
        pc.fsr_info[0] = static_cast<float>(settings_.texture_filter);
        pc.fsr_info[1] = static_cast<float>(active_aa);
        pc.fsr_info[2] = 0.0f;
        pc.fsr_info[3] = sharp;
        fill_extra(pc);
        run_pass(impl_->aa_tex, stage_w, stage_h, false, 0u,
            stage_tex, stage_tex, nullptr, impl_->samp_linear_clamp, pc);
        stage_tex = impl_->aa_tex;
        if (need_aa2_pass) {
            pc.fsr_info[2] = 7.0f;
            run_pass(impl_->aa2_tex, stage_w, stage_h, false, 0u,
                stage_tex, stage_tex, nullptr, impl_->samp_linear_clamp, pc);
            stage_tex = impl_->aa2_tex;
        }
    }

    if (need_upscale_pass) {
        SdlPostConstants pc{};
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
        fill_extra(pc);
        run_pass(impl_->upscale_tex, dst_iw, dst_ih, false, 6u,
            stage_tex, stage_tex, nullptr, impl_->samp_linear_clamp, pc);
        stage_tex = impl_->upscale_tex;
        stage_w = dst_iw;
        stage_h = dst_ih;
    }

    SdlPostConstants pc{};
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
    fill_extra(pc);
    SDL_GPUSampler *samp = (settings_.texture_filter == 0)
        ? impl_->samp_nearest_clamp : impl_->samp_linear_clamp;
    run_pass(impl_->present_offscreen, out_w_, out_h_, true, 12u, stage_tex, stage_tex, nullptr, samp, pc);
#endif
}

void SdlGpuBackend::begin_overlay(float ui_scale, float logical_w, float logical_h) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)ui_scale; (void)logical_w; (void)logical_h;
#else
    (void)ui_scale;
    if (!active()) return;
    impl_->ui_verts.clear();
    impl_->ui_logical_w = std::max(logical_w, 1.0f);
    impl_->ui_logical_h = std::max(logical_h, 1.0f);
#endif
}

void SdlGpuBackend::fill_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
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

void SdlGpuBackend::stroke_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    constexpr float t = 1.0f;
    fill_rect(x, y, w, t, r, g, b, a);
    fill_rect(x, y + h - t, w, t, r, g, b, a);
    fill_rect(x, y, t, h, r, g, b, a);
    fill_rect(x + w - t, y, t, h, r, g, b, a);
}

void SdlGpuBackend::draw_text(float x, float y, const char *text, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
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
            const float cell_u = static_cast<float>(kOverlayFontCell) / static_cast<float>(kOverlayFontAtlasW);
            const float cell_v = static_cast<float>(kOverlayFontCell) / static_cast<float>(kOverlayFontAtlasH);
            const float u0 = static_cast<float>(idx % kOverlayFontCols) * cell_u;
            const float v0 = static_cast<float>(idx / kOverlayFontCols) * cell_v;
            const float u1 = u0 + cell_u;
            const float v1 = v0 + cell_v;

            const float x0 = (cx / impl_->ui_logical_w) * 2.0f - 1.0f;
            const float x1 = ((cx + 8.0f) / impl_->ui_logical_w) * 2.0f - 1.0f;
            const float y0 = 1.0f - ((y - 1.0f) / impl_->ui_logical_h) * 2.0f;
            const float y1 = 1.0f - ((y + 9.0f) / impl_->ui_logical_h) * 2.0f;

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

void SdlGpuBackend::flush_overlay() {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    if (!active() || impl_->frame_cmd == nullptr || impl_->present_offscreen == nullptr) return;
    if (!impl_->ui_verts.empty()) {
        const std::uint32_t bytes = static_cast<std::uint32_t>(impl_->ui_verts.size() * sizeof(SdlUiVertex));
        if (impl_->ui_vb == nullptr || impl_->ui_vb_bytes < bytes) {
            if (impl_->ui_vb != nullptr) SDL_ReleaseGPUBuffer(impl_->dev, impl_->ui_vb);
            SDL_GPUBufferCreateInfo bi{SDL_GPU_BUFFERUSAGE_VERTEX, std::max(bytes, 512u * 1024u), 0};
            impl_->ui_vb = SDL_CreateGPUBuffer(impl_->dev, &bi);
            impl_->ui_vb_bytes = bi.size;
        }
        if (impl_->ui_xfer == nullptr || impl_->ui_xfer_bytes < bytes) {
            if (impl_->ui_xfer != nullptr) SDL_ReleaseGPUTransferBuffer(impl_->dev, impl_->ui_xfer);
            SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, std::max(bytes, 512u * 1024u), 0};
            impl_->ui_xfer = SDL_CreateGPUTransferBuffer(impl_->dev, &tb);
            impl_->ui_xfer_bytes = tb.size;
        }
        if (impl_->ui_xfer != nullptr) {
            if (void *p = SDL_MapGPUTransferBuffer(impl_->dev, impl_->ui_xfer, true)) {
                std::memcpy(p, impl_->ui_verts.data(), bytes);
                SDL_UnmapGPUTransferBuffer(impl_->dev, impl_->ui_xfer);
                SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(impl_->frame_cmd);
                SDL_GPUTransferBufferLocation loc{impl_->ui_xfer, 0};
                SDL_GPUBufferRegion reg{impl_->ui_vb, 0, bytes};
                SDL_UploadToGPUBuffer(cp, &loc, &reg, true);
                SDL_EndGPUCopyPass(cp);
            }
        }

        SDL_GPUColorTargetInfo ci{};
        ci.texture = impl_->present_offscreen;
        ci.load_op = SDL_GPU_LOADOP_LOAD;
        ci.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(impl_->frame_cmd, &ci, 1u, nullptr);
        if (rp != nullptr) {
            SDL_GPUViewport vp{0.0f, 0.0f, static_cast<float>(out_w_), static_cast<float>(out_h_), 0.0f, 1.0f};
            SDL_SetGPUViewport(rp, &vp);
            SDL_BindGPUGraphicsPipeline(rp, impl_->ui_pipeline);
            SDL_GPUBufferBinding vbb{impl_->ui_vb, 0};
            SDL_BindGPUVertexBuffers(rp, 0u, &vbb, 1u);
            SDL_GPUTextureSamplerBinding tb_samp{impl_->font_tex, impl_->samp_linear_clamp};
            SDL_BindGPUFragmentSamplers(rp, 0u, &tb_samp, 1u);
            SDL_DrawGPUPrimitives(rp, static_cast<Uint32>(impl_->ui_verts.size()), 1u, 0u, 0u);
            SDL_EndGPURenderPass(rp);
        }
    }
    impl_->ui_verts.clear();
#endif
}

bool SdlGpuBackend::can_accept_synthetic_frame() const noexcept {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    if (!active()) return false;
    SDL_GPUFence *fn = impl_->frame_fences[impl_->fence_idx];
    if (fn == nullptr) return true;
    return SDL_QueryGPUFence(impl_->dev, fn);
#else
    return false;
#endif
}

bool SdlGpuBackend::uses_blocking_vsync() const noexcept {
#if defined(P2_HAS_SDL3) && defined(P2_HAS_VULKAN_GPU)
    return active() && (impl_->cur_present_mode == SDL_GPU_PRESENTMODE_VSYNC);
#else
    return false;
#endif
}

bool SdlGpuBackend::present(bool allow_vsync, bool nonblocking) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)allow_vsync; (void)nonblocking;
    return false;
#else
    if (!active() || impl_->frame_cmd == nullptr) return false;
    const SDL_GPUPresentMode mode = impl_->pick_present_mode(allow_vsync, settings_.vsync);
    if (mode != impl_->cur_present_mode && impl_->window != nullptr) {
        impl_->cur_present_mode = mode;
        SDL_SetGPUSwapchainParameters(impl_->dev, impl_->window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
    }
    SDL_GPUTexture *swap_tex = nullptr;
    Uint32 sw = 0, sh = 0;
    const auto acquire = nonblocking ? SDL_AcquireGPUSwapchainTexture : SDL_WaitAndAcquireGPUSwapchainTexture;
    if (acquire(impl_->frame_cmd, impl_->window, &swap_tex, &sw, &sh) &&
        swap_tex != nullptr && impl_->present_offscreen != nullptr) {
        SDL_GPUBlitInfo bi{};
        bi.source.texture = impl_->present_offscreen;
        bi.source.w = static_cast<Uint32>(impl_->present_offscreen_w);
        bi.source.h = static_cast<Uint32>(impl_->present_offscreen_h);
        bi.destination.texture = swap_tex;
        bi.destination.w = sw;
        bi.destination.h = sh;
        bi.load_op = SDL_GPU_LOADOP_DONT_CARE;
        bi.filter = (settings_.texture_filter == 0) ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(impl_->frame_cmd, &bi);
    }
    SDL_GPUFence *&slot = impl_->frame_fences[impl_->fence_idx];
    if (slot != nullptr) {
        SDL_ReleaseGPUFence(impl_->dev, slot);
        slot = nullptr;
    }
    slot = SDL_SubmitGPUCommandBufferAndAcquireFence(impl_->frame_cmd);
    impl_->fence_idx = (impl_->fence_idx + 1u) % 2u;
    const bool submitted = (slot != nullptr);
    impl_->frame_cmd = nullptr;
    return submitted && swap_tex != nullptr && impl_->present_offscreen != nullptr;
#endif
}

bool SdlGpuBackend::capture_backbuffer_rgba(std::vector<std::uint32_t> &out_rgba, int &out_w, int &out_h) {
#if !defined(P2_HAS_SDL3) || !defined(P2_HAS_VULKAN_GPU)
    (void)out_rgba; (void)out_w; (void)out_h;
    return false;
#else
    if (!active() || impl_->present_offscreen == nullptr) return false;
    // Submit pending offscreen passes first if open, then re-acquire on present? Even cleaner:
    // download after flushing any open command buffer by submitting it cleanly with a fence!
    const bool had_open_cmd = (impl_->frame_cmd != nullptr);
    if (had_open_cmd) {
        SDL_GPUTexture *swap_tex = nullptr;
        Uint32 sw = 0, sh = 0;
        if (SDL_WaitAndAcquireGPUSwapchainTexture(impl_->frame_cmd, impl_->window, &swap_tex, &sw, &sh) &&
            swap_tex != nullptr) {
            SDL_GPUBlitInfo bi{};
            bi.source.texture = impl_->present_offscreen;
            bi.source.w = static_cast<Uint32>(impl_->present_offscreen_w);
            bi.source.h = static_cast<Uint32>(impl_->present_offscreen_h);
            bi.destination.texture = swap_tex;
            bi.destination.w = sw;
            bi.destination.h = sh;
            bi.load_op = SDL_GPU_LOADOP_DONT_CARE;
            bi.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(impl_->frame_cmd, &bi);
        }
        SDL_SubmitGPUCommandBuffer(impl_->frame_cmd);
        impl_->frame_cmd = nullptr;
    }

    out_w = impl_->present_offscreen_w;
    out_h = impl_->present_offscreen_h;
    const std::uint32_t bytes = static_cast<std::uint32_t>(out_w) * static_cast<std::uint32_t>(out_h) * 4u;
    SDL_GPUTransferBufferCreateInfo tb{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, bytes, 0};
    SDL_GPUTransferBuffer *dl = SDL_CreateGPUTransferBuffer(impl_->dev, &tb);
    if (dl == nullptr) return false;

    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(impl_->dev);
    if (cb == nullptr) {
        SDL_ReleaseGPUTransferBuffer(impl_->dev, dl);
        return false;
    }
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureRegion src_reg{impl_->present_offscreen, 0, 0, 0, 0, 0, static_cast<Uint32>(out_w), static_cast<Uint32>(out_h), 1};
    SDL_GPUTextureTransferInfo dst_info{dl, 0, static_cast<Uint32>(out_w), static_cast<Uint32>(out_h)};
    SDL_DownloadFromGPUTexture(cp, &src_reg, &dst_info);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    SDL_WaitForGPUFences(impl_->dev, true, &fence, 1u);
    SDL_ReleaseGPUFence(impl_->dev, fence);

    bool ok = false;
    if (void *p = SDL_MapGPUTransferBuffer(impl_->dev, dl, false)) {
        out_rgba.resize(static_cast<std::size_t>(out_w) * static_cast<std::size_t>(out_h));
        std::memcpy(out_rgba.data(), p, bytes);
        SDL_UnmapGPUTransferBuffer(impl_->dev, dl);
        ok = true;
    }
    SDL_ReleaseGPUTransferBuffer(impl_->dev, dl);
    return ok;
#endif
}

} // namespace p2_psp::gpu
