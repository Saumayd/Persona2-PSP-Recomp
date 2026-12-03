# Persona 2: Innocent Sin & Eternal Punishment — PSP Static Recompilation (Windows PC Port)

> **This fork adds _Shin Megami Tensei: Persona_ (PSP, ULUS-10432).** Status: the whole executable recompiles (4420 functions, 0 unsupported instructions), it boots through the ATLUS logo, and a new game can be started; see the [`p1` profile](profiles/p1/README.md). Progress notes: [docs/LEARNING.md](docs/LEARNING.md). Everything below describes the upstream Persona 2 port.

<p align="center">
  <img src="docs/images/p2is_cover.jpg" alt="Persona 2: Innocent Sin" width="280" />
  &nbsp;&nbsp;&nbsp;&nbsp;
  <img src="docs/images/p2ep_cover.jpg" alt="Persona 2: Eternal Punishment" width="280" />
</p>

A native Windows PC port of the **Persona 2 Duology** — **Persona 2: Innocent Sin (`ULUS-10584`)** and **Persona 2: Eternal Punishment (`NPJH-50581`, with English translation patch support)** — built through ahead-of-time PSP static recompilation (`psp_recomp`), a custom HLE PSP kernel/media/GE runtime, native Discord Rich Presence, and an SDL3 host frontend. Each game's MIPS binary is translated into C++, compiled natively for Windows, and linked against our PSP system/graphics/audio host runtime — without using an emulator CPU interpreter or JIT.

> **No game assets are included in this repository.** You must supply a legally obtained PSP dump of *Persona 2: Innocent Sin* (`ULUS-10584`) or *Persona 2: Eternal Punishment* (`NPJH-50581`) to extract, generate, and play.

---

## Key Features (Windows Port)

### Playability & Optimization
- **Ahead-of-Time Static Recompilation (`p2is` & `p2ep`):** Native C++ AOT compilation (`214` units / `10,610` functions for *Innocent Sin*; `237` units / `12,418` functions for *Eternal Punishment*) with targeted hot-unit `-O2` + `-Og` optimization and `-O3` host code.
- **Template-Specialized Software GPU:** Direct target-surface caching and compile-time specialized pixel/sprite/triangle paths in `profiles/p2_common/host/p2_soft_gpu.{hpp,cpp}`.
- **Native Audio Engine:** 8-channel summing mixer in SDL3 (`p2_sdl_host.cpp`) combining **FFmpeg ATRAC3 / ATRAC3+ (`sceAtrac`)** BGM streams with **`sceSasCore`** SFX and voice synthesis.
- **Discord Rich Presence & Native Game Metadata:** Automatic Discord Desktop IPC detection (`p2_discord_rpc.cpp`), embedded Windows icons & version info (`p2is.rc` / `p2ep.rc`), and an in-game `Discord RPC` toggle.
- **Standalone Clean-`PATH` Distribution:** Copies all required SDL3, FFmpeg, and MinGW/UCRT64 runtime DLLs directly beside `p2is.exe` / `p2ep.exe`.

### Frame Generation, Upscaling & Simulation Pacing
- **Decoupled Simulation & Display FPS:** Lock game simulation logic to **`1.0x Normal (30 Hz)`** while running display output at **`30 FPS`**, **`60 FPS`**, **`120 FPS`**, or **`Unlocked`** without speeding up gameplay or animations (or switch `Game Sim Speed` to **`Unlocked`** in the menu when desired).
- **Frame Generation (`profiles/p2_common/host/p2_postprocess.cpp`):**
  - **`Motion Smooth (Auto)`**: 16×16 block-matching motion estimation and synthesis with static UI/text guards and scene-cut protection for smooth `60 Hz` / `120 Hz` motion.
  - **`Blend Smooth`**: Lightweight temporal blending fallback.
  - **`Off`**: Native 30 Hz presentation cadence.
- **AMD FidelityFX™ FSR 1.0 Upscaling:** Multi-threaded 12-tap **EASU** (Edge-Adaptive Spatial Upscaling) + 5-tap **RCAS** (Robust Contrast-Adaptive Sharpening) with **`FSR 1.0 (Balanced)`** and **`FSR 1.0 (Ultra Crisp)`** presets alongside `Nearest` and `Linear`.

### Controls & In-Game Settings Menu (`F1`)
- **Full Input Support:** Plug-and-play SDL3 support for **Xbox, PlayStation, and standard Bluetooth controllers**, plus full **Keyboard** bindings and optional **Mouse Analog Stick** control.
- **In-Game Settings Overlay (`F1`):** Persistent settings saved to `p2_config.ini` next to the executable:
  - `Resolution` (`480x272` up to `2560x1440`), `Window Mode` (Windowed / Fullscreen), `Scaling` (Aspect Fit / Integer Scale / Stretch)
  - `Upscaler / FSR`, `Frame Gen`, `Display FPS`, `Game Sim Speed`, `VSync`, `FPS Overlay`
  - `Audio Volume` (`0–100%`), `Mute Audio`, `Reset Defaults`

| Gamepad / Action | Default Keyboard Binding |
| --- | --- |
| D-Pad | Arrow Keys |
| Analog Stick | `W` / `A` / `S` / `D` |
| Cross (`✕`) | `Z` / `Space` |
| Circle (`○`) | `X` / `Backspace` / `Esc` |
| Square (`□`) | `C` |
| Triangle (`△`) | `V` |
| `L` / `R` Triggers | `Q` / `E` |
| `Start` / `Select` | `Enter` / `Tab` |
| Open Settings Menu | `F1` |

---

## Project Layout

| Path | Description |
| --- | --- |
| `profiles/p2_common/` | Shared HLE PSP kernel, I/O (`disc.iso` / `ms0`), GE/software GPU, ATRAC3+ / SasCore audio, SDL3 host, input manager, FSR 1.0 & Frame Gen |
| `profiles/p2is/` | *Persona 2: Innocent Sin* (`ULUS-10584`) build profile, TOML analysis config, and prepare/generate scripts |
| `profiles/p2ep/` | *Persona 2: Eternal Punishment* (`NPJH-50581`) build profile, TOML analysis config, and prepare/generate scripts |
| `tools/` & `src/` | `psp_analyze`, `psp_recomp`, and `psprecomp_core` runtime |
| `PERSONA2_SETUP.md` | Full Windows toolchain & dump preparation guide |

---

## Building from Source (Windows MSYS2 UCRT64)

See [PERSONA2_SETUP.md](PERSONA2_SETUP.md) for the complete prerequisite list (`CMake`, `Ninja`, `MSYS2 UCRT64 GCC`, `SDL3`, `FFmpeg`, `pspdecrypt`).

### 1. Prepare Your Legal Game Dump
Place your legally dumped *Persona 2: Innocent Sin* (`ULUS-10584`) ISO somewhere local, then run:
```powershell
.\profiles\p2is\scripts\prepare_game.ps1 -IsoPath "PATH\TO\Persona2_IS_ULUS10584.iso" -ExtractUsrdir
```

### 2. Configure, Generate AOT C++, and Build
```powershell
cmake -S . -B out\p2is-win -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DPSPRECOMP_PROFILE=p2is `
  -DPSPRECOMP_GENERATED_OPT_LEVEL=g `
  -DPSPRECOMP_GENERATED_JOBS=6 `
  -DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=ON `
  -DCMAKE_PREFIX_PATH="C:/Users/<USER>/Projects/deps/SDL3-3.4.16;C:/msys64/ucrt64"

.\profiles\p2is\scripts\generate.ps1 -BuildDir "out\p2is-win"
cmake --build out\p2is-win -j 8
```

### 3. Verify & Run
```powershell
ctest --test-dir out\p2is-win --output-on-failure
.\out\p2is-win\bin\p2is.exe .\profiles\p2is\game
```

---

## Legal Disclaimer

**Persona 2: Innocent Sin** and **Persona 2: Eternal Punishment** are trademarks of ATLUS / SEGA. PlayStation and PSP are registered trademarks of Sony Interactive Entertainment Inc.

This open-source repository contains **only original reimplementation, tooling, and recompilation code** (`LICENSE`: MIT). It does not contain or distribute any copyrighted game binaries, disc images (`*.iso`), decrypted executables (`EBOOT.ELF`), audio/video assets, save files, or PSP firmware keys. Users are solely responsible for supplying assets from their own legally obtained copy.

## Acknowledgements

- Built upon the **[Yakumo](https://github.com/TeamGDB/Yakumo)** PSP static recompilation framework (`MIT License`, Copyright © 2026 PSPRecomp & Yakumo contributors).
- **AMD FidelityFX™ FSR 1.0** EASU/RCAS spatial upscaling concepts.
