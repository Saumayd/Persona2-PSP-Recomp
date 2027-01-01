## Persona 2 (PSP) Recompiler — Linux v1.2.2

Linux release matching **Windows v1.2.2**: fixes Eternal Punishment quick-build speed and HD texture lookup caching (`#45`), adds manual PPSSPP HD texture pack installation (`#43`), adds the opt-in build-time C++ code mod loader (`#44`), and ships all new QoL features alongside automatic SDL3 `3.4.16` source fallback.

No copyrighted game files are bundled.

### Downloads

- **Debian / Ubuntu (x86-64):** `Persona2-Linux-Desktop-v1.2.2-amd64.deb` (+ `.sha256`)
- **Portable Desktop App:** `Persona2-Linux-Desktop-v1.2.2.tar.gz` (+ `.sha256`)
- **CLI Builder Source:** `Persona2-PSP-Recompiler-linux-v1.2.2.tar.gz` (+ `.sha256`)

### Highlights in Linux v1.2.2

- **EP quick-build speed & HD texture lookup cache (`#45`):** Eternal Punishment defaults to `-O1 -g0` (`--opt-level {0,1,2}`), and `TexturePackManager` caches lookup results in O(1) to eliminate per-draw hashing storms.
- **Manual HD texture packs (`#43`):** **`Tools ▾ → Install HD texture pack (ZIP / folder)...`** (no rebuild needed), `p2_mods.py install-pack`, and `--hd-pack <path>`.
- **Build-time C++ code mods (`#44`):** `p2_mod_loader.py` (`p2mod.json`, documented in `MODDING.md`) with **`Tools ▾ → Select code mods folder...`** and `--code-mods <path>`.
- **In-game & desktop launcher QoL:** Borderless fullscreen (`F11`), focus-loss Mute/Pause, `F12` clean PNG screenshots, `2x`/`3x`/`4x` turbo (hold `` ` `` / toggle `F4`), quick-save slots `0–9` (`F6`/`F7`), `Swap O/X`, `Saves ▾` (Backup / Restore ZIP / Migrate), desktop `.desktop` shortcut creator, disk-space preflight, and non-blocking update checker.
- **Automatic SDL3 `3.4.16` source fallback** for Ubuntu 24.04 LTS / Debian Stable / Mint / SteamOS (`libsdl3-dev` in `.deb` `Recommends:`).

### Verification Status

- Validated on `ubuntu-latest` CI: C++ core/profile tests (`p2_display_schedule_tests`, `p2_cheats_tests`, `p2_texture_pack_tests`, `p2_render_tests`), full Python unit suite (`test_*.py` including `test_p2_mod_loader.py` and `test_linux_app.py` under `xvfb-run`), `dpkg-deb` metadata/content checks, and `.tar.gz` SHA-256 verification.
- Physical Linux GPU gameplay and live LTS SDL3 source compilation with a real ISO remain community-verified items.
