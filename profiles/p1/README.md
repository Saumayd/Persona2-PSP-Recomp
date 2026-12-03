# Persona 1 PSP profile (`p1`)

Profile for *Shin Megami Tensei: Persona* on PSP, US release **ULUS-10432**. It reuses the shared Persona 2 host in [`profiles/p2_common`](../p2_common/README.md): HLE kernel and I/O, GPU backends, audio, input and post-processing.

## Status

Milestone 0: the profile builds `p1.exe` and passes its bootstrap smoke test, but no game code is recompiled yet. Without generated code the executable links `host/generated_stub.cpp` and can only run `--smoke`. Preparing your dump (`prepare_game.ps1`) and generating code (`generate.ps1`) arrive in milestone 1.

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
