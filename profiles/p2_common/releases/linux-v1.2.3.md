## Persona 2 (PSP) Recompiler — Linux v1.2.3

Linux release matching **Windows v1.2.3**: introduces the native FSR 3.1-style multi-pass optical flow frame generation pipeline, dynamic `30/60 → 120/144/240/Auto Hz` pacing, and 8 upgraded scale-aware anti-aliasing modes including **`CMAA 2.0`** and 2-pass **`SMAA 2x Ultra (HQ)`**.

No copyrighted game files are bundled.

### Downloads

- **Debian / Ubuntu (x86-64):** `Persona2-Linux-Desktop-v1.2.3-amd64.deb` (+ `.sha256`)
- **Portable Desktop App:** `Persona2-Linux-Desktop-v1.2.3.tar.gz` (+ `.sha256`)
- **CLI Builder Source:** `Persona2-PSP-Recompiler-linux-v1.2.3.tar.gz` (+ `.sha256`)

### Highlights in Linux v1.2.3

- **FSR 3.1-style optical flow frame generation:** 3-pass hierarchical optical flow (`1/16` coarse → `1/8` fine → bilateral smooth) with disocclusion-aware bidirectional warping, `4×3` scene-cut detection, static UI/HUD lock, and neighborhood anti-ghosting clamping.
- **Dynamic frame-rate targets:** EMA-measured guest cadence tracking supports `30→60`, `30→120`, `60→120`, `60→144`, `60→240`, and `Auto (Monitor Hz)` (`framerate_mode=4/5/6`).
- **8 scale-aware AA modes (`P2_AA=0..7`):** `Off`, `FXAA 3.11 (Quality)`, `DLAA (Sharp)` (diagonal refinement), `MLAA (Morph)`, `SMAA 1x (Color Edge)`, `NFAA (Normal Filter)` (dual-radius), **`CMAA 2.0 (Sharp Shapes)`**, and 2-pass **`SMAA 2x Ultra (HQ)`**, paired with softened RCAS when AA is active and skipped redundant `1:1` upscale pass.
- **Inherited from v1.2.2:** EP `-O1` quick-build + O(1) HD texture cache (`#45`), manual HD texture pack installer (`#43`), opt-in build-time C++ code mod loader (`#44`), full QoL suite, and automatic SDL3 `3.4.16` source fallback.

### Verification Status

- Validated on `ubuntu-latest` CI: C++ core/profile tests (`p2_display_schedule_tests`, `p2_cheats_tests`, `p2_texture_pack_tests`, `p2_render_tests`), full Python unit suite (`test_*.py` under `xvfb-run`), `dpkg-deb` metadata/content checks, and `.tar.gz` SHA-256 verification.
- Physical Linux GPU gameplay and live LTS SDL3 source compilation with a real ISO remain community-verified items.
