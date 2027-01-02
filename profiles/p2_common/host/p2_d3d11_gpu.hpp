#pragma once

#include "p2_ge_state.hpp"
#include "p2_texture_pack.hpp"
#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <functional>
#include <filesystem>
#include <string>
#include <vector>

struct SDL_Window;

namespace p2_psp::gpu {

struct HwGpuSettings {
    int internal_scale{3}; // 1=480x272, 2=960x544, 3=1440x816, 4=1920x1080, 5=2400x1360, 6=2880x1632
    int xbrz_scale{0};     // TextureScalerMode: 0=Off, 2=2xBRZ, 3=3xBRZ, 4=4xBRZ, 5=MMPX2x, 6=Eagle2x, 7=HD Detail 2x
    int shader_preset{2};  // 0=Off, 1=FXAA, 2=Persona Vibrance, 3=CRT, 4=Bloom, 5=Cel Ink, 6=LCD, 7=Film, 8=CAS Sharpen
    int scaling_mode{0};   // 0=Aspect Fit, 1=Integer, 2=Stretch, 3=Zoom Fill (Crop)
    int texture_filter{4}; // 0=Nearest, 1=Linear, 2=FSR1 Balanced, 3=FSR1 Ultra Crisp, 4=FSR1 + Quality AA
    int aa_mode{7};        // 0=Off, 1=FXAA 3.11, 2=DLAA, 3=MLAA, 4=SMAA 1x, 5=NFAA, 6=CMAA 2.0, 7=SMAA 2x Ultra
    int rcas_sharpness{60}; // 0..100 (percent; -1 = auto from upscaler preset)
    int aa_strength{100};  // 50..150 (percent)
    bool ui_mask_protect{true}; // Protect 2D through-mode UI/dialogue from optical flow warping, AA, and RCAS
    int fg_debug{0};       // 0=Off, 1=Motion Vectors, 2=UI Mask
    int fg_quality{1};     // 0=Performance (Fast), 1=Balanced, 2=Quality (Ultra)
    int prompt_style{0};   // 0=PSP/Off, 1=PlayStation, 2=Xbox, 3=Nintendo Switch
    bool hd_textures{true};
    bool vsync{true};
    std::filesystem::path mods_dir;
};

// Direct3D 11 Hardware GPU Renderer & Post-Processing Pipeline for Persona 2 (PSP).
class D3D11GpuBackend {
public:
    D3D11GpuBackend();
    ~D3D11GpuBackend();

    bool initialize(SDL_Window *window, const std::string &game_title, const HwGpuSettings &settings);
    void shutdown();
    [[nodiscard]] bool active() const noexcept;

    void update_settings(const HwGpuSettings &settings);
    void on_window_resized();

    void apply_draw(const psprecomp::GuestMemory &memory, const DrawCall &call);
    void apply_transfer(const psprecomp::GuestMemory &memory, const BlockTransfer &transfer);

    void begin_display_frame(std::uint32_t fb_addr,
        const std::function<const std::uint32_t*()> &fallback);
    void render_scene_pass(float interp_t, int frame_gen_mode);

    void begin_overlay(float ui_scale, float logical_w, float logical_h);
    void fill_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a);
    void stroke_rect(float x, float y, float w, float h, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a);
    void draw_text(float x, float y, const char *text, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a);
    void flush_overlay();
    bool present(bool allow_vsync = true, bool nonblocking = false);
    void end_overlay_and_present();

    bool capture_backbuffer_rgba(std::vector<std::uint32_t> &out_rgba, int &out_w, int &out_h);

    [[nodiscard]] bool can_accept_synthetic_frame() const noexcept;
    [[nodiscard]] int output_width() const noexcept { return out_w_; }
    [[nodiscard]] int output_height() const noexcept { return out_h_; }
    [[nodiscard]] std::size_t hd_texture_count() const noexcept { return tex_pack_.entry_count(); }

private:
    struct Impl;
    Impl *impl_{};
    TexturePackManager tex_pack_;
    HwGpuSettings settings_{};
    int out_w_{960};
    int out_h_{544};
};

} // namespace p2_psp::gpu
