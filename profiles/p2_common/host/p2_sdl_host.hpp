#pragma once

#include "p2_cheats.hpp"
#include "p2_d3d11_gpu.hpp"
#include "p2_display_schedule.hpp"
#include "p2_input.hpp"
#include "p2_postprocess.hpp"
#include "p2_savestate.hpp"
#include "p2_soft_gpu.hpp"
#include "p2_sdl_gpu.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#if defined(P2_ANDROID_APP)
#include <unordered_map>
#endif

struct SDL_AudioStream;
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Window;

namespace p2_psp {

class SdlHost {
public:
    ~SdlHost();

    bool initialize(const std::string &title, double target_hz, psprecomp::GuestMemory &memory, bool headless,
        const std::filesystem::path &game_dir);
    void shutdown();

    [[nodiscard]] bool active() const noexcept { return window_ != nullptr; }
    [[nodiscard]] bool headless() const noexcept { return headless_; }
    [[nodiscard]] bool quit_requested() const noexcept;
    [[nodiscard]] std::uint64_t presented_frames() const noexcept { return presented_frames_; }
    [[nodiscard]] double measured_fps() const noexcept { return measured_fps_; }
    [[nodiscard]] SoftwareGpu &gpu() noexcept { return gpu_; }

    PadSnapshot poll_input();
    void present_frame(const psprecomp::GuestMemory &memory, std::uint32_t fb_addr, std::uint32_t stride,
        std::uint32_t format, std::uint32_t sync = 1u);
    void queue_audio(const std::int16_t *pcm_stereo, std::size_t frames);
    void queue_channel_audio(std::size_t channel, const std::int16_t *pcm_stereo, std::size_t frames);
    void mix_audio_stream(SDL_AudioStream *stream, int additional_bytes);
    void set_master_volume(int percent) noexcept;
    void set_muted(bool muted) noexcept;
    void configure_cheats(const std::filesystem::path &game_dir, std::string_view disc_id,
        std::uint32_t data_segment_start = 0x08BD0000u);
    [[nodiscard]] CheatEngine &cheats() noexcept { return cheats_; }
    void configure_savestates(psprecomp::Runtime *runtime, const std::filesystem::path &game_dir,
        std::string_view disc_id, std::string_view profile_id);
    void service_top_level_step(psprecomp::Runtime &rt);

private:
    struct AutoInputEvent {
        std::uint64_t start_frame{};
        std::uint64_t end_frame{};
        std::uint32_t buttons{};
    };
    struct AutoHostKey {
        std::uint64_t frame{};
        std::uint32_t key{};
    };

    void pump_events(bool force = false);
    void apply_auto_input(PadSnapshot &snap) const;
    void record_display_frame(bool submitted);
    bool render_and_present_pixels(const std::uint32_t *src_rgba);
    bool render_and_present_hw(float interp_t, int frame_gen_mode, bool allow_vsync, bool scheduled);
    void emit_display_frame(float interpolation, bool allow_vsync, bool scheduled);
    std::optional<DisplaySchedule::Time> service_display_tick(bool allow_synthetic = true);
    void recreate_window_for_backend();
    void apply_window_icon() const;
    void update_title();
    void maybe_dump_frame(std::size_t non_black_pixels);
    void maybe_dump_hw_frame();
    void save_screenshot_rgba(int w, int h, const std::uint32_t *rgba);
    void update_focus_and_speed_state();
    [[nodiscard]] bool is_turbo_active() const noexcept;
    [[nodiscard]] float active_speed_multiplier() const noexcept;
    [[nodiscard]] bool use_display_schedule() const noexcept;
    [[nodiscard]] double query_monitor_hz() const noexcept;
    [[nodiscard]] std::string frame_dump_path() const;
    void install_gpu_sinks();
    [[nodiscard]] ControllerFamily resolved_prompt_family() const;
    [[nodiscard]] int resolved_gpu_prompt_style() const;

    struct DisplaySettings {
        int resolution_index{1}; // 0:480x272, 1:960x544, 2:1280x720, 3:1440x816, 4:1920x1080, 5:2560x1440
        bool fullscreen{false};
        int window_mode{0};    // 0:Windowed, 1:Borderless Fullscreen, 2:Exclusive Fullscreen
        int scaling_mode{0};   // 0:Aspect Fit, 1:Integer, 2:Stretch, 3:16:9 Fill (Crop)
        int texture_filter{4}; // 0:Nearest, 1:Linear, 2:FSR 1.0 Balanced, 3:FSR 1.0 Ultra Crisp, 4:FSR 1.0 + Quality AA
        int aa_mode{7};        // 0:Off, 1:FXAA 3.11, 2:DLAA, 3:MLAA, 4:SMAA 1x, 5:NFAA, 6:CMAA 2.0, 7:SMAA 2x Ultra
        int rcas_sharpness{60}; // 0..100 (percent)
        int aa_strength{100};  // 50..150 (percent)
        bool ui_mask_protect{true};
        int fg_debug{0};       // 0:Off, 1:Motion Vectors, 2:UI Mask
        int frame_gen{1};      // 0:Off, 1:FSR 3.1 Optical Flow, 2:Blend Smooth
        int fg_base_mode{0};   // 0:Auto (Detect), 1:30 FPS Base, 2:60 FPS Base
        int fg_multiplier{0};  // 0:Auto (Match Target), 1:2x (Safe), 2:3x (Balanced), 3:4x (Max)
        int fg_quality{1};     // 0:Performance (Fast), 1:Balanced, 2:Quality (Ultra)
        int framerate_mode{1}; // 0:30 FPS, 1:60 FPS, 2:120 FPS, 3:Unlocked, 4:144 FPS, 5:240 FPS, 6:Auto (Monitor Hz)
        int sim_speed_mode{0}; // 0:1.0x Normal (30 Hz), 1:Unlocked
        int turbo_speed{0};    // 0:2x, 1:3x, 2:4x
        int focus_loss_mode{1}; // 0:Keep Running, 1:Mute, 2:Pause, 3:Mute & Pause
        bool swap_confirm{false}; // Swap Cross / Circle (JP <-> Western)
        int quicksave_slot{0}; // 0..9
        bool vsync{true};
        int show_fps_hud{1};   // 0:Off, 1:FPS Only, 2:FPS + Graph
        int master_volume{100};
        bool muted{false};
        bool discord_rpc{true};
        std::string discord_app_id;

        // Visual, audio, prompts & input enhancements:
#if defined(P2_ANDROID_APP)
        int gpu_backend{2};    // Vulkan
#else
        int gpu_backend{1};    // Direct3D 11
#endif
        int internal_scale{3}; // 1..6
        bool hd_textures{true};
        int xbrz_scale{0};     // 0:Off, 2:2xBRZ, 3:3xBRZ, 4:4xBRZ, 5:MMPX 2x, 6:Eagle 2x, 7:HD Detail 2x
        int shader_preset{2};  // 0..8 (Off, FXAA, Persona Vibrance, CRT, Bloom, Cel Ink, LCD, Warm Film, CAS)
        int audio_quality{1};  // 0:Standard, 1:Hi-Fi Clean (Float + Soft-Limiter)
        int prompt_style{0};   // 0:Auto, 1:PlayStation, 2:Xbox, 3:Nintendo Switch, 4:PSP Classic
        bool show_control_hints{true};
        int autosave_mode{2};   // 0:Off, 1:30s, 2:60s, 3:2m, 4:Exit Only
        int autosave_resume{0}; // 0:Banner Prompt, 1:Auto-Load on Launch, 2:Manual Only
        ControlBindings controls{ControlBindings::defaults()};
    };

    void load_config();
    void save_config(bool force_user_save = false) const;
    void apply_window_and_graphics(bool resize_window);
    void ensure_active_gpu_backend();
    void apply_framerate_setting();
    [[nodiscard]] int current_tab_item_count() const noexcept;
    void adjust_menu_item(int index, int delta);
    void activate_menu_item(int index);
    void handle_overlay_mouse_click(float win_x, float win_y);
    void handle_overlay_mouse_move(float win_x, float win_y);
    void render_overlay(int backend_kind); // 0:sw, 1:d3d11, 2:vulkan
    [[nodiscard]] std::string config_file_path() const;

    std::string base_title_{"Persona 2 (PSP)"};
    std::filesystem::path game_dir_;
    std::filesystem::path mods_dir_;
    std::string dump_frame_path_;
    std::vector<std::uint64_t> dump_frames_;
    std::vector<AutoInputEvent> auto_inputs_;
    std::vector<AutoHostKey> auto_host_keys_;
    std::size_t next_auto_host_key_{};
    DisplaySettings settings_{};
    double target_hz_{30.0};
    bool lock_30hz_{true};
    bool headless_{true};
    bool fullscreen_{false};
    bool log_display_{false};
    bool skip_auto_save_{false};
    bool script_only_input_{false};
#if defined(P2_ANDROID_APP)
    std::unordered_map<std::int64_t, std::uint32_t> touch_fingers_;
    std::uint32_t touch_pressed_{};
    bool touch_auto_fade_{true};
    bool touch_left_handed_{};
    bool touch_haptics_{};
    bool mobile_keep_awake_{true};
    int touch_size_{1};
    int mobile_pad_action_{};
    std::chrono::steady_clock::time_point last_touch_activity_{std::chrono::steady_clock::now()};
#endif
    bool settings_open_{false};
    bool eat_game_input_{false};
    bool window_focused_{true};
    bool turbo_held_{false};
    bool turbo_toggled_{false};
    bool pending_screenshot_{false};
    bool pending_gfx_apply_{false};
    bool pending_gfx_resize_{false};
    bool backend_initialized_{false};
    bool have_latched_scene_{false};
    bool new_guest_frame_ready_{false};
    int menu_tab_{0}; // 0: Video, 1: System, 2: Controls, 3: Cheats
    int menu_cursor_{0};
    int controls_scroll_{0};
    int controls_col_{0};    // 0: Keyboard column, 1: Controller column
    int cheats_scroll_{0};
    int capturing_action_{-1};
    bool capturing_pad_{false};
    CheatEngine cheats_;
    std::vector<std::string> persisted_cwcheats_on_;
    std::vector<std::string> persisted_cwcheats_off_;

    enum class PendingStateOp { None, QuickSave, QuickLoad, AutoSave, LoadAutoSave, AutoSaveThenQuit };
    void request_state_op(PendingStateOp op);
    void refresh_savestate_info();
    void show_toast(std::string message, double seconds = 3.5);
    [[nodiscard]] bool autosave_eligible_now() const noexcept;
    [[nodiscard]] std::filesystem::path autosave_path() const;
    [[nodiscard]] std::filesystem::path autosave_backup_path() const;
    [[nodiscard]] std::filesystem::path quicksave_path() const;

    psprecomp::Runtime *runtime_{};
    std::string state_disc_id_;
    std::string state_profile_id_;
    std::filesystem::path savestate_dir_;
    PendingStateOp pending_state_op_{PendingStateOp::None};
    bool has_autosave_cfg_in_ini_{false};
    bool seen_game_input_{false};
    bool restored_from_state_{false};
    std::uint64_t restored_vblank_base_{0u};
    bool startup_autosave_checked_{false};
    bool exit_save_done_{false};
    std::uint32_t exit_save_wait_frames_{0u};
    int desktop_load_slot_{0}; // 0:Auto-Save, 1:Quick-Save
    std::chrono::steady_clock::time_point last_autosave_time_{std::chrono::steady_clock::now()};
    SaveStateInfo autosave_info_{};
    SaveStateInfo quicksave_info_{};
    std::string toast_text_;
    std::chrono::steady_clock::time_point toast_until_{};

    float ui_scale_{2.0f};
    float ui_logical_w_{454.0f};
    float ui_logical_h_{278.0f};
    std::chrono::steady_clock::time_point last_ui_activity_{};
    std::chrono::steady_clock::time_point last_pump_{};
    std::uint64_t max_frames_{};
    std::uint64_t presented_frames_{};
    bool dumped_non_black_{false};
    std::uint32_t last_fb_addr_{};
    std::uint32_t last_fb_stride_{};
    std::uint32_t last_fb_format_{};
    bool last_fb_was_sync0_{false};
    std::uint32_t black_frame_streak_{0u};

    psprecomp::GuestMemory *memory_{};
    SDL_Window *window_{};
    SDL_Renderer *renderer_{};
    SDL_Texture *texture_{};
    SDL_Texture *fsr_texture_{};
    int fsr_tex_w_{0};
    int fsr_tex_h_{0};
    SDL_AudioStream *audio_stream_{};

    SoftwareGpu gpu_;
    gpu::D3D11GpuBackend d3d11_gpu_;
    gpu::SdlGpuBackend sdl_gpu_;
    int active_backend_{0}; // 0:Software, 1:D3D11, 2:Vulkan

    InputManager input_;
    PadSnapshot last_pad_{};
    std::vector<std::uint32_t> frame_rgba_;
    std::vector<std::uint32_t> latched_frame_rgba_;
    std::vector<std::uint32_t> prev_frame_rgba_;
    std::vector<std::uint32_t> interp_rgba_;
    std::vector<std::uint32_t> fsr_rgba_;
    bool have_prev_frame_{false};
    FrameInterpolator interpolator_;
    Fsr1Upscaler fsr_;
    DisplaySchedule display_schedule_;
    std::uint64_t last_hw_dump_frame_{};

    struct AudioRing {
        static constexpr std::size_t kCapacityFrames = 44100u;
        std::array<std::int16_t, kCapacityFrames * 2u> pcm{};
        std::size_t read_pos{0u};
        std::size_t write_pos{0u};
        std::size_t count{0u};
        double frac_pos{0.0};
        float fade_gain{0.0f};
        float hold_l{0.0f};
        float hold_r{0.0f};
        std::int64_t last_push_ms{0};
        bool was_active{false};
    };
    static constexpr std::size_t kAudioChannels = 8u;

    std::chrono::steady_clock::time_point fps_window_start_{};
    std::uint32_t fps_frames_{};
    std::uint32_t fps_submitted_{};
    double measured_fps_{};
    std::array<float, 120> frame_ms_ring_{};
    std::array<bool, 120> frame_fg_ring_{};
    std::size_t frame_ring_idx_{0u};
    std::size_t frame_ring_count_{0u};
    DisplaySchedule::Time last_display_emit_{};

    std::mutex audio_mutex_;
    std::array<AudioRing, kAudioChannels> audio_rings_{};
    int master_volume_{100};
    bool audio_muted_{false};
    int audio_quality_{1};
    float dc_prev_in_l_{0.0f}, dc_prev_out_l_{0.0f};
    float dc_prev_in_r_{0.0f}, dc_prev_out_r_{0.0f};
};

[[nodiscard]] SdlHost &sdl_host();

} // namespace p2_psp
