## Persona 2 (PSP) Recompiler — Linux v1.2.4

Linux release matching **Windows v1.2.4**: adds shared-memory compute optical flow (`p2_flow.comp`), 2-MRT UI-vs-3D mask protection, analytic Jimenez-style SMAA Area LUT, high-DPI overlay font atlas with 120-sample frame-time sparkline, `1×–6×` internal scale, live `F2`/`F3` hotkeys, and `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)` frame pacing.

No copyrighted game files are bundled.

### Downloads

- **Debian / Ubuntu (x86-64):** `Persona2-Linux-Desktop-v1.2.4-amd64.deb` (+ `.sha256`)
- **Portable Desktop App:** `Persona2-Linux-Desktop-v1.2.4.tar.gz` (+ `.sha256`)
- **CLI Builder Source:** `Persona2-PSP-Recompiler-linux-v1.2.4.tar.gz` (+ `.sha256`)

### Highlights in Linux v1.2.4

- **Compute optical flow (`p2_flow.comp`):** `8×8` shared-memory (`10×10` tiled) compute shader for fine and smooth passes on SDL3 GPU Vulkan, with automatic fragment-pass (`4→5→6`) fallback.
- **2-MRT UI-vs-3D mask (`R8_UNORM`):** Protects 2D HUD, dialogue, and sprites from optical-flow warping, AA, and RCAS while excluding clears, `240×136` pure-black quadrant clears, full-screen/strip quads, RT source blits, `>=480×240` RGBA video quads, and transparent pixels (`alpha < 0.25`). Scene-cut gating now runs before UI-mask early return.
- **Analytic SMAA Area LUT (`160×80` RGBA8):** Generated in C++ (no external binary blobs) and sampled by `SMAA 1x` and 2-pass `SMAA 2x Ultra (HQ)`.
- **High-DPI overlay, sparkline, sliders & hotkeys:** `512×192` smooth fallback font atlas on Linux (`Consolas` on Windows), `FPS Overlay` (`Off` / `FPS Only` / `FPS + Graph` 120-sample sparkline), `RCAS Sharpness` (`0–100%`), `AA Strength` (`50–150%`), `UI Mask Protect`, `FG Debug View` (`Motion Vectors` / `UI Mask`), internal scale `1×–6×`, and live `F2` (cycle Frame Gen) / `F3` (cycle AA) hotkeys.
- **Performance & pacing:** Linux `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)` precision pacing, folded Vulkan `prev_scene_tex` snapshot copy, and GPU-to-GPU render-target blits in `apply_transfer()`.
- **Inherited from v1.2.3 / v1.2.2:** Native FSR 3.1-style optical flow FG with `30/60 → 120/144/240/Auto Hz`, 8 scale-aware AA modes (`P2_AA=0..7`), EP `-O1` quick-build + O(1) HD texture cache (`#45`), manual HD texture pack installer (`#43`), opt-in C++ code mod loader (`#44`), full QoL suite, and automatic SDL3 `3.4.16` source fallback.

### Verification Status

- Validated on `ubuntu-latest` CI: C++ core/profile tests (`p2_display_schedule_tests`, `p2_cheats_tests`, `p2_texture_pack_tests`, `p2_render_tests`), full Python unit suite (`test_*.py` under `xvfb-run`), `dpkg-deb` metadata/content checks, and `.tar.gz` SHA-256 verification.
- Physical Linux GPU gameplay and the `clock_nanosleep` pacing path on real Linux hardware remain community-verified items.
