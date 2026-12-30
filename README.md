<h1 align="center">Persona 2 on Windows, Linux &amp; Android</h1>

<p align="center">
  <img src="docs/images/p2is_cover.jpg" alt="Persona 2: Innocent Sin cover" width="230" />
  <img src="docs/images/p2ep_cover.jpg" alt="Persona 2: Eternal Punishment cover" width="230" />
</p>

Return to Sumaru City in **Persona 2: Innocent Sin** and **Persona 2: Eternal Punishment**. Build both PSP titles as native Windows, Linux, or Android games from your own disc dumps, bring your saves, and choose which patches to play with.

**[Download v1.2 (Windows & Android)](https://github.com/Saumayd/Persona2-PSP-Recomp/releases/tag/v1.2)** · **[Download Linux v1.2](https://github.com/Saumayd/Persona2-PSP-Recomp/releases/tag/linux-v1.2)** · [Windows setup](profiles/p2_common/WINDOWS_SETUP.md) · [Linux setup](profiles/p2_common/LINUX_SETUP.md) · [Android setup](profiles/p2_common/packaging/android/ANDROID_SETUP.md)

[Quick start](#quick-start) · [Supported discs](#supported-discs-and-optional-add-ons) · [Graphics & AA](#graphics-antialiasing-and-controls) · [Saves](#saves-and-backups) · [Troubleshooting](#troubleshooting)

## Quick start

- **Windows 10/11 (64-bit):** Extract **`Persona2-PSP-Recompiler-v1.2-win64.zip`**, run **`Persona2Recompiler.exe`**, choose your PSP ISO, pick optional patches, click **Build game**, then **Play last build**.
- **Linux (64-bit):** Install **`Persona2-Linux-Desktop-v1.2-amd64.deb`** (or extract **`Persona2-Linux-Desktop-v1.2.tar.gz`** and run `./"Persona 2 Recompiler"`). CLI users can run `profiles/p2_common/tools/build_linux.py --list-patches`. See [LINUX_SETUP.md](profiles/p2_common/LINUX_SETUP.md) for package dependencies (`libsdl3-dev`, `xdelta3`, `p7zip-full`, `python3-pycryptodome`).
- **Android (ARM64):** Extract **`Persona2-PSP-Android-Recompiler-v1.2-win64.zip`** on Windows, run **`Persona2AndroidRecompiler.exe`**, choose your ISO and patches, and build/deploy your APK over USB ADB or MTP.

No copyrighted game files are included. All launchers keep incompatible patches visible with their exact edition requirements and support both `pspdecrypt` and trusted local Python decryptors.

## Supported discs and optional add-ons

| Game | Recognized disc IDs | Optional add-ons |
| --- | --- | --- |
| **Innocent Sin** | `ULUS-10584`, `ULES-01557`, `NPJH-50329`, `ULJM-05759` | **USA (`ULUS-10584`):** Japanese voices (undub), JP PS1 restoration (`uncensored`), HD interface, upscaled portraits, Xbox prompts. **Europe (`ULES-01557`):** French translation `v1.2.1`, HD interface (adds the French HD UI add-on automatically when combined with French). **USA & Europe:** Climax Theatre (Windows patcher). |
| **Eternal Punishment** | `NPJH-50581`, `ULJM-06081` | English translation for `NPJH-50581` (Windows patcher), PPSSPP HD textures (`v0.50`), Xbox prompts, and restored HD opening. Already-translated ISOs build directly. |

All editions support **Auto-Save & Quick-Resume** (`F5` quick-save, `F9` quick-load, timed/exit auto-saves), built-in cheats, and PSP CWCheat `.ini` / `cheat.db` files. For **Climax Theatre Imported Films**, supply `PSP/GAME/NPJH50329` containing `PARAM.PBP` and `quest01.EDAT`–`quest08.EDAT`. [Mod sources and credits](profiles/p2_common/README.md#optional-mods-on-windows)

## Graphics, antialiasing and controls

Press **F1** / **Tab** on desktop (or open the **Video** / **Filter** tabs on Android) to configure:

- **Renderers:** Software, Direct3D 11, Vulkan, and optional Direct3D 12 (Windows); Vulkan and Software (Linux / Android).
- **FSR 1.0 pipeline:** Multi-pass 12-tap anisotropic EASU upscaling, 4-tap rotated-grid supersampled downsampling, and output-space safe-lobe RCAS sharpening.
- **Antialiasing (`P2_AA=0..5`):** `Off`, `FXAA Quality`, `DLAA (Sharp)`, `MLAA (Morph)`, **`SMAA 1x (Color Edge)`** *(default — keeps UI/text stems and 90° corners crisp)*, and `NFAA (Normal Filter)`.
- **HD Textures & 2D Filter:** Unreplaced textures stay sharp when HD textures are on; 2× detail smoothing is opt-in under **2D Filter → `HD Detail 2x (Smooth)`** (`P2_XBRZ=7`).
- **Frame generation & pacing:** 30 / 60 / 120 Hz / unlocked display targets with a 30 Hz simulation lock, plus persistent settings in `p2_config.ini`.

Use **Backup saves** in either desktop launcher to copy `SAVEDATA` and `AUTOSAVE` before switching builds or upgrading.

## Saves and upgrades

| File or folder | Location |
| --- | --- |
| Windows cache & logs | `%LOCALAPPDATA%\Persona2Recompiler` (`Setup.log`) |
| Linux desktop / CLI workspaces | `~/.local/share/Persona2Recompiler/LinuxDesktop` / `~/.local/share/Persona2Recompiler` |
| Save slots & auto-saves | `game/ms0/PSP/SAVEDATA` and `game/ms0/PSP/AUTOSAVE` |
| Installed mods & packs | `game/mods` |

To upgrade the original first Innocent Sin Windows ZIP, see [UPGRADE_FIRST_WINDOWS_BUILD.md](profiles/p2_common/UPGRADE_FIRST_WINDOWS_BUILD.md).

## Troubleshooting

- **Missing patch or greyed-out checkbox:** Check the detected disc ID against the table above; each card lists its requirement directly.
- **HD textures or custom prompts not showing:** Enable **HD Textures** on a hardware renderer. For custom button art, set **Prompt Style** to **PSP Original**.
- **Video issues:** Use **Video test** (`Test Vulkan` / `Test SW`) in the launcher to run safely without overwriting `p2_config.ini`.
- **Build stopped:** Open `Setup.log` (Windows) or **Build log** (Linux) and include the disc ID, selected patches, and first error when opening an [issue](https://github.com/Saumayd/Persona2-PSP-Recomp/issues).

## Development & license

For manual builds, see [PERSONA2_SETUP.md](PERSONA2_SETUP.md). Profiles live in [profiles/p2is](profiles/p2is) and [profiles/p2ep](profiles/p2ep), with shared runtime, rendering, tests, and packaging under [profiles/p2_common](profiles/p2_common).

Built on the [Yakumo PSP recompilation framework](https://github.com/TeamGDB/Yakumo). Repository code is licensed under the [MIT license](LICENSE). Supply your own legally obtained PSP disc dumps and saves. Persona 2 belongs to ATLUS/SEGA.
