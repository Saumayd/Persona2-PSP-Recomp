## Persona 2 (PSP) Recompiler — Linux v1.2

Full native Linux upgrade bringing the Linux desktop app and CLI builder up to
**Windows v1.2 feature parity**. No copyrighted game files are bundled.

### Downloads

- **Debian / Ubuntu (x86-64):** `Persona2-Linux-Desktop-v1.2-amd64.deb` (+ `.sha256`)
- **Portable Desktop App:** `Persona2-Linux-Desktop-v1.2.tar.gz` (+ `.sha256`)
- **CLI Builder Source:** `Persona2-PSP-Recompiler-linux-v1.2.tar.gz` (+ `.sha256`)

### Highlights & Feature Parity with Windows v1.2

- **FSR 1.0 + 6 selectable AA modes (`P2_AA=0..5`):** Multi-pass 12-tap EASU /
  4-tap RGSS downsample / safe-lobe RCAS plus `Off`, `FXAA Quality`,
  `DLAA (Sharp)`, `MLAA (Morph)`, `SMAA 1x (Color Edge)` (default), and
  `NFAA (Normal Filter)`.
- **HD Textures & European / French v1.2.1:** HD texture loading separated from
  opt-in `HD Detail 2x (Smooth)`, European `ULES-01557` saves/cheats/texture
  roots, Innocent Sin HD UI (`308752`) on USA & Europe, and layered French HD UI
  add-on (`P2IS-HD-FR-v1.2.1.zip`) when combined with `french`.
- **Upgraded Desktop App & CLI Optional Patches:** Always-visible patch cards
  with descriptions and compatibility hints: French `v1.2.1`, JP PS1 restoration
  (`uncensored`, pure Python), Japanese voices (`undub`), HD interface, upscaled
  portraits, Xbox button prompts, Eternal Punishment HD textures (`ep-hd`),
  restored EP opening (`ep-opening`), and **Auto-Save & Quick-Resume**
  (`autosave`).
- **Safe video & decryptor parity:** **Test Vulkan** / **Test SW** safe-video
  launch buttons, local Python decryptor support alongside auto-built pinned
  `pspdecrypt`, cross-platform `.7z` extraction (`7z`/`7zz`/`7za`/`bsdtar`), and
  actionable missing-dependency errors.
- **GE & gameplay fixes:** Cadence/frame timing (`#29`), GE material colors
  (`#34`), dark scenery/palettes/thin lines (`#38`), built-in cheats + CWCheat
  (`#25`), 512-line texture-pack keys (`#22`), prompt-atlas detection (`#23`),
  and F1 menu gamepad hat fix (`#24`).

### Dependencies

- Core: `python3 python3-tk build-essential cmake ninja-build libsdl3-dev libavcodec-dev libavutil-dev glslang-tools xdg-utils git libssl-dev zlib1g-dev ca-certificates`
- Optional patches: `xdelta3` (French/undub), `p7zip-full` or `libarchive-tools` (undub/portraits), `python3-pycryptodome` (`ep-hd`).
- Upstream **Climax Theatre** and **Eternal Punishment English** patchers require Windows; supply a pre-patched ISO on Linux.

### Verification Status

- Built and validated on `ubuntu-latest` CI: C++ core and profile tests
  (`p2_display_schedule_tests`, `p2_cheats_tests`, `p2_texture_pack_tests`,
  `p2_render_tests`), Python unit tests (`test_*.py` including `test_build_linux.py`
  and `test_linux_app.py` under `xvfb-run`), `dpkg-deb` metadata/content checks,
  and `.tar.gz` SHA-256 verification.
- Live Vulkan/SDL3 gameplay on physical Linux GPUs with real ISOs still needs
  community verification (SDL3 dev packages may require Ubuntu 25.04+, Debian
  Trixie/Sid, or a custom `CMAKE_PREFIX_PATH`).
