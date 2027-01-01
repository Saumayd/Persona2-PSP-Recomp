# Building Persona 2 on Linux (v1.2.4)

The native Linux desktop app and command-line builder bring the Linux port up to
feature parity with the Windows v1.2.4 recompiler:

- **Graphics & AA:** Vulkan (default) and software renderers, reimplemented
  multi-pass FSR 1.0 (12-tap EASU / 4-tap RGSS downsample / output-space RCAS),
  and 6 selectable antialiasing options under **F1 → Video → Anti-Aliasing**
  (`P2_AA=0..5`): `Off`, `FXAA Quality`, `DLAA (Sharp)`, `MLAA (Morph)`,
  `SMAA 1x (Color Edge)` (default), and `NFAA (Normal Filter)`.
- **Optional patches & mods:** French translation `v1.2.1`, French HD UI add-on,
  HD interface (`ULUS-10584` and `ULES-01557`), upscaled portraits, Japanese
  voices (`undub`), JP PS1 restoration (`uncensored`), Xbox button prompts,
  Eternal Punishment HD textures (`ep-hd`), restored EP opening (`ep-opening`),
  and **Auto-Save & Quick-Resume** (`autosave`).
- **HD texture separation:** Unreplaced textures stay sharp when HD textures are
  enabled; 2× detail smoothing is opt-in under **2D Filter → `HD Detail 2x (Smooth)`**.
- **Editions & saves:** USA (`ULUS-10584`), Europe (`ULES-01557`), Japan
  (`ULJM-05759`, `NPJH-50329`), and Eternal Punishment (`ULJM-06081`, `NPJH-50581`)
  with PSP save import, built-in cheats, and CWCheat support.
- **Decryptors:** Native `pspdecrypt` on `PATH`, auto-built pinned GitHub
  revision (`linux_pspdecrypt.py`), or a trusted local Python decryptor script.

### Dependencies

Core build dependencies (Debian/Ubuntu package names — works on Ubuntu 24.04 LTS,
Debian Stable, Mint, and SteamOS too because `build_linux.py` automatically
downloads, verifies, and builds pinned **SDL3 3.4.16** from source when system
`libsdl3-dev` is absent):

```sh
python3 python3-tk build-essential cmake ninja-build \
libavcodec-dev libavutil-dev glslang-tools xdg-utils git libssl-dev \
zlib1g-dev ca-certificates
```

If your distro lacks `libsdl3-dev`, install the windowing/audio/Vulkan headers so
the automatic SDL3 source build enables desktop display and audio drivers:

```sh
libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev \
libxss-dev libwayland-dev libxkbcommon-dev libasound2-dev libpulse-dev libvulkan-dev
```

(Pass `--sdl3-dir /path/to/SDL3` to use a custom SDL3 prefix, or
`--no-sdl3-fallback` to fail if system `libsdl3-dev` is missing.)

Optional patch tools:

- `xdelta3` — required for **French translation** and **Japanese voices (undub)**
- `p7zip-full` (`7z`) or `libarchive-tools` (`bsdtar`) — required for **undub** and **upscaled portraits**
- `python3-pycryptodome` — required for **Eternal Punishment HD textures (`ep-hd`)**

> Upstream **Climax Theatre** and **Eternal Punishment English** patchers are
> Windows-only executables. Patch your ISO on Windows first and supply the
> already-patched ISO on Linux without enabling those checkboxes.

### Desktop app

Run `./"Persona 2 Recompiler"` from the portable archive, or install the `.deb`
and launch **Persona 2 Recompiler** from your applications menu. The app uses
`~/.local/share/Persona2Recompiler/LinuxDesktop` and provides **Test Vulkan** /
**Test SW** safe-video buttons alongside **Play**.

### Command-line builder

List supported patches:

```sh
python3 profiles/p2_common/tools/build_linux.py --list-patches
```

Build with optional patches, saves, and/or local Python decryptor:

```sh
python3 profiles/p2_common/tools/build_linux.py "/path/to/Persona 2.iso" \
  --patches "is-hd,autosave" \
  --saves "/path/to/PSP/SAVEDATA"
```

For European Innocent Sin with French `v1.2.1` and the French HD UI add-on:

```sh
python3 profiles/p2_common/tools/build_linux.py "/path/to/ULES-01557.iso" \
  --patches "french,is-hd,autosave"
```

For Innocent Sin restoration from your own Japanese PS1 BIN (`SLPS-02100`):

```sh
python3 profiles/p2_common/tools/build_linux.py "/path/to/ULUS-10584.iso" \
  --patches "uncensored,is-hd,autosave" \
  --psx-bin "/path/to/SLPS-02100.bin"
```

Rerunning the same command reuses `~/.local/share/Persona2Recompiler` and skips
occupied save slots. Switching patches produces a separate workspace so existing
saves are never overwritten.

### Manual HD texture packs & code mods

- **Manual HD texture pack (no rebuild needed):** Use **Tools → Install HD
  texture pack (ZIP / folder)...** in the desktop app, copy the pack into
  `~/.local/share/Persona2Recompiler/.../build/bin/textures/<DISC_ID>/` (or
  `~/Documents/Persona2/textures/<DISC_ID>/`), or pass `--hd-pack <path>` to
  `build_linux.py`.
- **Build-time C++ code mods (`p2mod.json`):** See [MODDING.md](MODDING.md)
  (**Tools → Select code mods folder...** or `--code-mods <path>`).
