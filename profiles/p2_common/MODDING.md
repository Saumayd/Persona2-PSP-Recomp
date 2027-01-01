# Build-Time Code Mods (`p2mod.json`)

Persona 2 PSP Recomp includes an opt-in build-time C++ code mod loader so
community overhaul mods (new combat systems, compendium additions, battle hooks,
etc.) can be distributed as small standalone packages and injected between PSP
code translation and native compilation — without shipping a forked launcher.

> **Security notice:** Code mods compile arbitrary C/C++ directly into your game
> executable. Only enable mods from authors whose source code you trust.

## Folder layout

Place one or more mod folders inside a directory (for example
`%LOCALAPPDATA%\Persona2Recompiler\CodeMods\` on Windows or
`~/.local/share/Persona2Recompiler/CodeMods/` on Linux), or select a single mod
folder directly via **Tools → Select code mods folder...** in the launcher (or
`--code-mods <path>` on the CLI):

```text
CodeMods/
  press-turn-overhaul/
    p2mod.json
    include/
      mod_hooks.hpp
    src/
      mod_main.cpp
```

Vanilla `generated/` files are never modified. When code mods are enabled,
`p2_mod_loader.py` stages a separate `generated-modded/` directory and writes
`p2_mods_manifest.cmake`, which both `profiles/p2is/CMakeLists.txt` and
`profiles/p2ep/CMakeLists.txt` include automatically. Modded builds also get
their own build ID under `Games/` so vanilla saves and builds stay untouched.

## `p2mod.json` schema

```json
{
  "id": "press-turn-overhaul",
  "name": "EP Combat Overhaul",
  "version": "1.0.0",
  "author": "AuthorName",
  "description": "Short summary shown in logs.",
  "profiles": ["p2ep"],
  "disc_ids": ["NPJH50581", "ULJM06081"],
  "sources": ["src/mod_main.cpp"],
  "include_dirs": ["include"],
  "defines": ["P2_MOD_PRESS_TURN=1"],
  "hooks": [
    {
      "file": "generated_unit_*.cpp",
      "anchor": "func_08801234(ctx);",
      "mode": "after",
      "code": "\n    p2mod_on_battle_turn(ctx);",
      "include": "mod_hooks.hpp",
      "expected_matches": 1
    }
  ]
}
```

### Fields

- **`id`** *(required)*: Lowercase identifier (`a-z`, `0-9`, `.`, `_`, `-`).
- **`profiles`** *(required)*: Array containing `"p2is"` and/or `"p2ep"`.
- **`disc_ids`** *(optional)*: Restrict the mod to specific disc IDs (dashes optional).
- **`sources`** *(optional)*: Relative paths to `.cpp`/`.cc`/`.cxx`/`.c` files copied into `_mods/<id>/`.
- **`include_dirs`** *(optional)*: Relative header directories added to target include paths.
- **`defines`** *(optional)*: Preprocessor defines (`NAME` or `NAME=VALUE`).
- **`hooks`** *(optional)*: Code-injection rules applied to staged translated C++ files:
  - `file`: filename or glob inside `generated-modded/` (e.g. `generated_unit_0042.cpp` or `generated_unit_*.cpp`).
  - `anchor`: exact string to match (or regex pattern when `"regex": true`).
  - `mode`: `"before"`, `"after"`, or `"replace"`.
  - `code`: C++ snippet to insert or substitute.
  - `include`: optional header added once as `#include "<header>"` in each patched file.
  - `expected_matches`: strongly recommended — fails the build loudly if a different game revision changes match counts.
