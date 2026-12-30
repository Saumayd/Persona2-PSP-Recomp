## Persona 2 (PSP) Recompiler — Linux v1.2.1

Linux update bringing **automatic SDL3 3.4.16 source fallback** for LTS distros, cleaner `.deb` dependencies, ZIP save backups, and distro-aware install hints — alongside everything from Linux v1.2.

No copyrighted game files are bundled.

### Downloads

- **Debian / Ubuntu (x86-64):** `Persona2-Linux-Desktop-v1.2.1-amd64.deb` (+ `.sha256`)
- **Portable Desktop App:** `Persona2-Linux-Desktop-v1.2.1.tar.gz` (+ `.sha256`)
- **CLI Builder Source:** `Persona2-PSP-Recompiler-linux-v1.2.1.tar.gz` (+ `.sha256`)

### What's New in Linux v1.2.1

- **Automatic SDL3 3.4.16 source fallback:** When system `libsdl3-dev` (`SDL3Config.cmake`) is not installed (e.g. Ubuntu 24.04 LTS, Debian Stable, Linux Mint, SteamOS), `build_linux.py` automatically downloads, SHA-256 verifies (using the pinned hash from `android_sources.json`), builds, and caches SDL3 `3.4.16` under `~/.local/share/Persona2Recompiler/Toolchain/sdl3-3.4.16`, passing `-DSDL3_DIR`, `-DCMAKE_PREFIX_PATH`, and `-DCMAKE_BUILD_RPATH`.
- **LTS-friendly `.deb` packaging:** Moved `libsdl3-dev` from hard `Depends:` to `Recommends:` (alongside recommended X11/Wayland/audio/Vulkan headers for SDL3 source builds), so `apt install` succeeds cleanly on Ubuntu 24.04 LTS and Debian 12.
- **New CLI flags:** `--sdl3-dir PATH` to use a custom SDL3 prefix, and `--no-sdl3-fallback` to fail if system `libsdl3-dev` is absent.
- **Backup saves (ZIP):** One-click `Backup saves` button in the Linux desktop app exporting `SAVEDATA` and `AUTOSAVE`.
- **Distro-aware missing-tool hints:** Tailored `apt`, `dnf`, and `pacman` install commands (noting `libsdl3-dev` is optional when building SDL3 from source).
- **Mobile UI & shared fixes from `main`:** Includes `enum Tab0Item`, mobile Filter tab `Anti-Aliasing` / `2D filter` controls, zero-warning HLSL, and updated `README.md` / `site/index.html`.

### Dependencies

- Core: `python3 python3-tk build-essential cmake ninja-build libavcodec-dev libavutil-dev glslang-tools xdg-utils git libssl-dev zlib1g-dev ca-certificates`
- SDL3: `libsdl3-dev` (optional — auto-built from source when absent). For desktop display/audio support when building SDL3 from source, install `libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libwayland-dev libxkbcommon-dev libasound2-dev libpulse-dev libvulkan-dev`.
- Optional patches: `xdelta3`, `p7zip-full` or `libarchive-tools`, `python3-pycryptodome`.

### Verification Status

- Built and validated on `ubuntu-latest` CI: C++ core/profile tests (`p2_display_schedule_tests`, `p2_cheats_tests`, `p2_texture_pack_tests`, `p2_render_tests`), Python unit tests (`test_*.py` including new SDL3 detection/fallback/cache tests and `test_linux_app.py` under `xvfb-run`), `dpkg-deb` metadata/content checks, and `.tar.gz` SHA-256 verification.
- Physical Linux GPU gameplay and end-to-end LTS SDL3 source compilation with a real ISO remain community-verified items.
