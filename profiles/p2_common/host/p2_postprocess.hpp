#pragma once

#include <cstdint>
#include <vector>

namespace p2_psp {

/// Estimates 16x16 block motion vectors and synthesizes an intermediate RGBA32 frame
/// between `prev` and `curr` (`width` x `height`) at interpolation factor `t` in (0, 1).
class FrameInterpolator {
public:
    void prepare_motion(const std::uint32_t *prev, const std::uint32_t *curr, int width, int height);
    void synthesize(const std::uint32_t *prev, const std::uint32_t *curr, int width, int height, float t,
        std::vector<std::uint32_t> &out) const;

private:
    struct BlockMv {
        std::int8_t dx{};
        std::int8_t dy{};
    };

    int width_{};
    int height_{};
    int blocks_x_{};
    int blocks_y_{};
    bool scene_cut_{false};
    std::vector<BlockMv> mvs_;
};

/// Post-process antialiasing methods supported across CPU and GPU backends.
enum class AntiAliasingMode : int {
    Off = 0,
    FxaaQuality = 1,
    Dlaa = 2,
    Mlaa = 3,
    Smaa1x = 4,
    Nfaa = 5,
    Cmaa2 = 6,
    SmaaUltra = 7,
};

/// Multi-threaded AMD FidelityFX Super Resolution 1.0 (EASU + RCAS) software upscaler
/// with selectable edge-directed antialiasing (FXAA Quality, DLAA, MLAA, SMAA 1x, NFAA).
class Fsr1Upscaler {
public:
    Fsr1Upscaler();
    ~Fsr1Upscaler();

    Fsr1Upscaler(const Fsr1Upscaler &) = delete;
    Fsr1Upscaler &operator=(const Fsr1Upscaler &) = delete;

    /// Applies only the selected antialiasing method at native resolution (`src_w` x `src_h`).
    void apply_aa(const std::uint32_t *src, int src_w, int src_h, std::vector<std::uint32_t> &out,
        AntiAliasingMode aa_mode);

    /// Upscales `src` (`src_w` x `src_h` RGBA32) into `out` (`dst_w` x `dst_h` RGBA32).
    /// `sharpness` controls RCAS strength in [0.0, 1.0].
    /// `aa_mode` selects the pre-EASU antialiasing pass (0 = off, 1 = FXAA, 2 = DLAA, 3 = MLAA, 4 = SMAA 1x, 5 = NFAA).
    void upscale(const std::uint32_t *src, int src_w, int src_h, std::vector<std::uint32_t> &out, int dst_w, int dst_h,
        float sharpness = 0.60f, int aa_mode = 4);

private:
    struct Impl;
    Impl *impl_{};
    std::vector<std::uint32_t> aa_buf_;
    std::vector<std::uint32_t> easu_buf_;
};

} // namespace p2_psp
