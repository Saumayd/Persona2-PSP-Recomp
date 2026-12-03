# Learning log — Persona 1 PSP port

One section per milestone: what was done, what was learned, and what was surprising. The goal is to make the static recompilation process understandable to anyone reading the history later.

## Milestone 0 — fork, toolchain and an empty `p1` profile

**Done**

- Forked Persona2-PSP-Recomp, which itself descends from Yakumo and PSPRecomp.
- Installed the MSYS2 UCRT64 toolchain (GCC, CMake, Ninja, SDL3, FFmpeg) and built the Persona 2 profile without any game data as a baseline: 5/5 tests pass.
- Added a pre-commit hook (`.githooks/pre-commit`) that refuses disc images, `EBOOT`/`DATA.BIN`/`PARAM.SFO`, ELF/PRX files and any `profiles/*/game` or `profiles/*/generated` output, even when forced past `.gitignore`.
- Added `profiles/p1`, which builds `p1.exe` and passes a smoke test that checks the profile identity.

**Learned**

- **A profile is the game-specific half of the port.** The framework (`src/`, `include/psprecomp/`, `tools/`) knows nothing about any game. A profile supplies the identity (disc ID, save ID, memory size), the host code (HLE modules that stand in for the PSP operating system, graphics, audio, input) and, later, the generated C++.
- **Persona 2 already split its host into `profiles/p2_common`.** `p1` reuses it: `main.cpp` only fills a `ProfileIdentity` and calls `p2_psp::run_bootstrap`.
- **Why it builds without the game.** Recompiled code lives in `profiles/<id>/generated/`. While that folder is empty, CMake links `host/generated_stub.cpp`, which defines `register_generated_functions` as a no-op. The runtime then has 0 guest functions, so the bootstrap can start but cannot run the game.
- **What `--smoke` checks.** It runs the bootstrap (identity, runtime setup) and exits before looking for game files. It proves that the profile links and starts, nothing more.
- **What milestone 1 will use.** `psp_analyze` reads the decrypted `EBOOT.ELF`: it finds functions, imports (calls into PSP system libraries, identified by NIDs) and relocations. `psp_recomp` then emits one C++ function per guest function into `generated/`. The unsupported-instruction count, truncated-function count and list of imported libraries show how much new work P1 needs compared with P2.

**Surprising**

- Upstream gained two commits within minutes of forking. Comparisons have to be made against the commit the branch started from, not against a moving `upstream/main`.
- The shared host hardcodes `p2_config.ini` as the settings file name. That is harmless for now, because the file lives next to each `.exe`.

## Milestones 1–2 — analysis, missing HLE and first frames

**Done**

- Prepared the user's own ULUS-10432 dump. The ISO walker and the Persona 2 preparation tool needed only a new disc-ID entry. `EBOOT.BIN` is encrypted, and `SYSDIR/BOOT.BIN` is all zeros, so `pspdecrypt` is required.
- `psp_analyze` and `psp_recomp` handled the whole executable: 4420 functions, 96 generated units, 0 unsupported instructions, 0 truncated functions, 93441 relocations with none invalid.
- Implemented the 4 imports Persona 2 never used: `sceKernelSetCompiledSdkVersion500_505`, `sceIoCloseAsync`, `sceKernelLoadModule`, `sceUmdDeactivate`. The test `p1_hle_imports_covered` keeps the count of uncovered imports at 0.
- Merged upstream's fix for the crash on exit.
- The game boots through a loading screen and a notice screen to the ATLUS logo, and a new game can be started.

**Learned**

- **Same engine family.** Persona 1 PSP's module is named `pspsys`, like Persona 2's, and it imports from the same 22 system libraries. 189 of its 193 imports were already covered by `p2_common`.
- **A NID names a system function.** Imports are 32-bit hashes of function names. The repo's `configs/nids.csv` maps the known ones. Unknown ones show up as raw hex with `P2_STUB_TRACE=1`, and their arguments in the trace (`a0=0x05050010`, SDK 5.05) help identify them against public NID lists.
- **Async I/O has two halves.** `sceIoCloseAsync` only starts the close. The game collects the result with `sceIoPollAsync` or `sceIoWaitAsyncCB`, and only then is the file descriptor released.
- **Headless runs stop by design.** Without a window the bootstrap stops after 5 million dispatches (`P2_MAX_DISPATCHES`), and the crash that looked like a game failure was the exit path.
- **Look at more than one frame.** `P2_DUMP_FRAME` overwrites the image every 30 frames. `P2_MAX_FRAMES` picks the moment, and `P2_AUTO_INPUT=start-end:button` presses buttons. The white "⊗ Confirm" screen was the game waiting for Cross, not a hang.

**Surprising**

- The notice screen's text is missing only in the software renderer used headless. The windowed D3D11 renderer draws it. A capture from one backend is not proof about the other.
