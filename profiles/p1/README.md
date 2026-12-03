# Persona 1 PSP profile (`p1`)

Profile for *Shin Megami Tensei: Persona* on PSP, US release **ULUS-10432**. It reuses the shared Persona 2 host in [`profiles/p2_common`](../p2_common/README.md): HLE kernel and I/O, GPU backends, audio, input and post-processing.

## Status

The full executable recompiles: 4420 functions, 0 unsupported instructions, 0 truncated functions, and every one of its 193 imports has HLE. The game boots through the ATLUS logo and a new game can be started with the default (D3D11) renderer. Known issue: the software renderer (used headless and with `P2_DUMP_FRAME`) leaves the boot notice screen's text blank.

Without generated code, the executable links `host/generated_stub.cpp` and can only run `--smoke`.

## Preparing your dump

Decrypting `EBOOT.BIN` needs [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPL-3.0, not included). On this disc `SYSDIR/BOOT.BIN` is all zeros, so it cannot replace decryption.

```powershell
.\profiles\p1\scripts\prepare_game.ps1 -IsoPath "C:\path\to\Persona_ULUS-10432.iso" -PspDecryptPath "C:\path\to\pspdecrypt.exe"
.\profiles\p1\scripts\generate.ps1 -BuildDir out/p1-win
```

Expected SHA-256 values: `EBOOT.BIN` `30990909958a3b6e4c09872abb5626e4c130a3b3e8e84f4bef809465dfa629de`, decrypted `EBOOT.ELF` `260691d0d0a0f797c71957f11cdbc62666c5f877ec139b2e742ff4c426c03926`.

Run it: `.\out\p1-win\bin\p1.exe .\profiles\p1\game`. Z or Space acts as Cross, and F1 opens settings.

## Game data

You need your own legally dumped ULUS-10432 disc image. This repository never contains the ISO, `EBOOT.BIN`, the decrypted `EBOOT.ELF` or code generated from them. `profiles/p1/game/` and `profiles/p1/generated/` are ignored by Git, and the pre-commit hook in `.githooks/` rejects them (enable it with `git config core.hooksPath .githooks`).

## Building (Windows, MSYS2 UCRT64)

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
cmake -S . -B out/p1-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=p1 -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build out/p1-win -j 4
ctest --test-dir out/p1-win --output-on-failure
.\out\p1-win\bin\p1.exe --smoke
```

Required MSYS2 packages: `mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sdl3,ffmpeg}` (`ccache` is optional).
