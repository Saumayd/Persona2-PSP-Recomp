#!/usr/bin/env python3
"""Build Persona 2 PSP games natively on Linux with optional Windows-parity patches."""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace

import p2_mods
import prepare_p2_iso as prep
from setup_build import (
    PATCHES,
    SOURCE,
    SOURCES,
    edition,
    import_player_saves,
    install_visuals,
    progress,
    run,
    validate_executable,
    verified_download,
)

WINDOWS_ONLY_PATCHES = {"theatre", "english"}
PATCH_DESCRIPTIONS = {
    "french": ("ULES01557", "French translation (v1.2.1) — requires xdelta3; adds French HD UI add-on with is-hd"),
    "uncensored": ("ULUS10584", "Uncensored (JP PS1 BIN) — pure-Python SLPS-02100 restoration (pass --psx-bin)"),
    "undub": ("ULUS10584", "Japanese voices (undub) — requires xdelta3 and 7z/bsdtar"),
    "is-hd": ("ULUS10584|ULES01557", "HD interface (Karasu GameBanana pack; overlays French add-on with french)"),
    "portraits": ("ULUS10584", "Upscaled portraits — requires 7z/bsdtar (enables is-hd automatically)"),
    "is-prompts": ("ULUS10584", "Xbox button prompts for Innocent Sin"),
    "ep-hd": ("p2ep", "PPSSPP HD textures v0.50 for Eternal Punishment (requires pycryptodome)"),
    "ep-prompts": ("p2ep", "Xbox button prompts for Eternal Punishment"),
    "ep-opening": ("p2ep", "Restored HD opening movie for Eternal Punishment"),
    "autosave": ("p2is|p2ep", "Auto-Save & Quick-Resume (periodic auto-saves, F5 quick-save, F9 quick-load)"),
    "theatre": ("ULUS10584|ULES01557", "Climax Theatre DLC (requires Windows patcher or pre-patched ISO)"),
    "english": ("NPJH50581", "Eternal Punishment English patch (requires Windows patcher or pre-patched ISO)"),
}


def resolve_options(disc: str, raw_patches: str) -> tuple[str, set[str]]:
    requested = set(filter(None, (item.strip() for item in raw_patches.split(","))))
    unsupported = sorted(requested & WINDOWS_ONLY_PATCHES)
    if unsupported:
        names = ", ".join(unsupported)
        raise ValueError(
            f"Patch(es) require the Windows upstream patcher: {names}. "
            "Patch the ISO on Windows first and supply the already-patched ISO without the flag."
        )
    return edition(disc, requested)


def resolve_decrypt_args(args) -> list[str]:
    script = getattr(args, "python_decrypt_script", None)
    interp = getattr(args, "python_decrypt_interpreter", None)
    if script:
        script = script.resolve(strict=True)
        if not script.is_file() or script.suffix.lower() != ".py":
            raise ValueError("Select a local Python script (.py).")
        if not interp:
            interp = Path(sys.executable)
        interp = validate_executable(interp, {"python", "python3", "python.exe", "python3.exe"},
                                       "Decryptor Python interpreter")
        return ["--python-decrypt-script", str(script), "--python-decrypt-interpreter", str(interp)]
    pspdecrypt = getattr(args, "pspdecrypt", None)
    if pspdecrypt:
        return ["--pspdecrypt", str(pspdecrypt.resolve(strict=True))]
    return []


def compute_install_id(digest: str, options: set[str], py_script: Path | None) -> str:
    base = digest if not options else (digest + "|" + ",".join(sorted(options)))
    identity = hashlib.sha256(base.encode()).hexdigest()[:16] if options else digest[:16]
    if "french" in options:
        identity = hashlib.sha256(f"{identity}|{SOURCES['is_french']['sha256']}".encode()).hexdigest()[:16]
    if py_script is not None:
        script_digest = prep.sha256_file(py_script.resolve(strict=True))
        identity = hashlib.sha256(f"{identity}|python|{script_digest}".encode()).hexdigest()[:16]
    return identity


def resolve_xdelta(args) -> Path | None:
    xdelta = getattr(args, "xdelta", None)
    if xdelta:
        return xdelta.resolve(strict=True)
    found = shutil.which("xdelta3")
    return Path(found) if found else None


def check_patch_tools(options: set[str], xdelta: Path | None, psx_bin: Path | None) -> None:
    if ("french" in options or "undub" in options) and xdelta is None:
        raise ValueError("Selected patch requires xdelta3 on PATH (or pass --xdelta).")
    if ("undub" in options or "portraits" in options) and not (
        shutil.which("7z") or shutil.which("7zz") or shutil.which("7za") or shutil.which("bsdtar")
    ):
        raise ValueError("Selected patch requires 7z (p7zip-full / 7zip) or bsdtar to extract .7z archives.")
    if "uncensored" in options and (psx_bin is None or not psx_bin.is_file()):
        raise ValueError("Uncensored requires your original Japanese Innocent Sin PS1 BIN (--psx-bin SLPS-02100).")
    if "ep-hd" in options:
        try:
            import Crypto.Cipher.AES  # noqa: F401
        except ImportError as exc:
            raise ValueError(
                "Eternal Punishment HD textures require pycryptodome (install python3-pycryptodome)."
            ) from exc


def build(args):
    import fcntl

    dump = args.dump.resolve(strict=True)
    disc = prep.iso_disc_id(dump)
    profile, options = resolve_options(disc, getattr(args, "patches", ""))
    xdelta = resolve_xdelta(args)
    psx_bin = getattr(args, "psx_bin", None)
    if psx_bin is not None:
        psx_bin = psx_bin.resolve(strict=True)
    check_patch_tools(options, xdelta, psx_bin)
    py_script = getattr(args, "python_decrypt_script", None)
    digest = prep.sha256_file(dump)
    identity = compute_install_id(digest, options, py_script)
    install = args.work.resolve() / f"{profile}-{identity}"
    install.mkdir(parents=True, exist_ok=True)
    with (install / ".build.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise ValueError("This game is already being built in the selected workspace.") from exc
        build_args = SimpleNamespace(**vars(args))
        build_args.options = options
        build_args.xdelta = xdelta
        build_args.psx_bin = psx_bin
        build_args.digest = digest
        build_args.work = args.work.resolve()
        return build_install(build_args, dump, profile, install)


def _prepare_game_dir(args, dump: Path, profile: str, game: Path, work_root: Path, options: set[str]) -> None:
    cache = work_root / "Downloads"
    with tempfile.TemporaryDirectory(prefix=".prepare-", dir=game.parent) as temporary:
        root = Path(temporary)
        staged_iso = dump
        if "french" in options:
            xdelta = resolve_xdelta(args)
            if xdelta is None:
                raise ValueError("The Innocent Sin French translation requires xdelta3.")
            progress(24, "Downloading and applying the Innocent Sin French translation")
            patch = verified_download(cache, "is_french", "P2IS_FR_v1.2.1.xdelta")
            patched = root / "french.iso"
            try:
                run([xdelta, "-d", "-s", staged_iso, patch, patched], timeout=300)
            except subprocess.CalledProcessError as exc:
                raise ValueError(
                    "The French patch could not be applied. Use a clean European ULES-01557 ISO, "
                    "or select an already-translated ISO without the French option."
                ) from exc
            if prep.iso_disc_id(patched) != "ULES01557":
                raise ValueError("The French patch did not create a matching European ISO.")
            staged_iso = patched
        if "undub" in options:
            xdelta = resolve_xdelta(args)
            if xdelta is None:
                raise ValueError("The Innocent Sin undub requires xdelta3.")
            progress(24, "Downloading and applying the Innocent Sin undub")
            archive = verified_download(cache, "undub", "p2is_undub.7z")
            extracted = root / "undub"
            p2_mods.extract_archive(archive, extracted, verified_7z=True)
            patch = next(extracted.glob("*.xdelta"), None)
            if patch is None:
                raise ValueError("The undub package did not contain an .xdelta patch.")
            patched = root / "undub.iso"
            run([xdelta, "-d", "-s", staged_iso, patch, patched], timeout=300)
            staged_iso = patched

        progress(35, "Preparing the PSP executable and disc image")
        staged = root / "game"
        arguments = ["--profile", profile, "--iso", str(staged_iso), "--game-dir", str(staged)]
        arguments += resolve_decrypt_args(args)
        if prep.main(arguments):
            raise ValueError("PSP disc preparation failed.")
        if "uncensored" in options:
            import restore_is

            psx_bin = getattr(args, "psx_bin", None)
            if psx_bin is None or not Path(psx_bin).is_file():
                raise ValueError("Select your original Japanese Innocent Sin PS1 BIN (SLPS-02100).")
            progress(40, "Restoring Innocent Sin dialogue, portrait and symbols from your PS1 BIN")
            restored = root / "restored.iso"
            restore_is.build(Path(psx_bin), staged / "disc.iso", restored)
            restored.replace(staged / "disc.iso")
            print("Verified 17 dialogue events, two battle labels, four map events and one portrait.", flush=True)
        digest = getattr(args, "digest", None)
        if digest:
            (staged / ".source-sha256").write_text(digest, encoding="ascii")
        staged.rename(game)


def build_install(args, dump: Path, profile: str, install: Path) -> Path:
    build_dir = install / "build"
    bin_dir = build_dir / "bin"
    game = bin_dir / "game"
    bin_dir.mkdir(parents=True, exist_ok=True)
    elf = game / "EBOOT.ELF"
    options = set(getattr(args, "options", set()))
    work_root = getattr(args, "work", install.parent)

    if not elf.is_file() or not (game / "disc.iso").is_file():
        if game.exists():
            raise ValueError(f"Existing game directory is incomplete: {game}")
        _prepare_game_dir(args, dump, profile, game, work_root, options)
    if args.saves:
        import_player_saves(args.saves.resolve(strict=True), game / "ms0/PSP/SAVEDATA", profile, None)
    if options:
        install_visuals(SimpleNamespace(work=work_root), options, game)

    common = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
              "-DPSPRECOMP_BUILD_RECOMPILER_GUI=OFF", "-DPSPRECOMP_BUILD_TESTS=OFF",
              "-DPSPRECOMP_BUILD_PROFILE_TESTS=OFF"]
    compiler = install / "compiler"
    progress(49, "Building the native recompiler")
    run(["cmake", "-S", SOURCE, "-B", compiler, *common])
    run(["cmake", "--build", compiler, "--target", "psp_recomp", "-j", args.jobs])
    recompiler = compiler / "psp_recomp"
    token = hashlib.sha256((prep.sha256_file(elf) + prep.sha256_file(recompiler)).encode()).hexdigest()
    generated = install / f"generated-{token[:16]}"
    if not generated.is_dir():
        progress(56, "Translating PSP machine code")
        with tempfile.TemporaryDirectory(prefix=".generate-", dir=install) as temporary:
            stage = Path(temporary) / "generated"
            stage.mkdir()
            run([recompiler, elf, "--auto", stage])
            if not (stage / "generated_registry.cpp").is_file():
                raise ValueError("PSP recompilation did not produce a registry.")
            stage.rename(generated)

    progress(66, "Building the Linux game")
    run(["cmake", "-S", SOURCE, "-B", build_dir, *common, f"-DPSPRECOMP_PROFILE={profile}",
         f"-D{profile.upper()}_GENERATED_DIR={generated}", "-DPSPRECOMP_GENERATED_OPT_LEVEL=0",
         "-DPSPRECOMP_AOT_PRODUCTION_FASTPATHS=ON", "-DP2_REQUIRE_DESKTOP_MEDIA=ON"])
    run(["cmake", "--build", build_dir, "--target", "Yakumo", "-j", args.jobs])
    exe = bin_dir / profile
    configs = bin_dir / "configs"
    configs.mkdir(exist_ok=True)
    shutil.copy2(SOURCE / "configs/nids.csv", configs / "nids.csv")
    settings = bin_dir / "p2_config.ini"
    if not settings.exists():
        settings.write_text(
            "gpu_backend=2\nhd_textures=1\nprompt_style=4\ntexture_filter=4\naa_mode=4\n",
            encoding="ascii",
        )
    progress(94, "Verifying the playable build")
    run([exe, "--smoke"], cwd=bin_dir, timeout=60)
    progress(100, "Ready to play")
    return exe


def print_patches() -> None:
    for profile in ("p2is", "p2ep"):
        print(f"{profile}:")
        for key in sorted(PATCHES[profile]):
            supported, desc = PATCH_DESCRIPTIONS[key]
            print(f"  {key:<12s} [{supported}]  {desc}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", type=Path, nargs="?", help="Path to your PSP ISO")
    parser.add_argument("--list-patches", action="store_true", help="List supported optional patches and exit")
    parser.add_argument("--work", type=Path, default=Path.home() / ".local/share/Persona2Recompiler")
    parser.add_argument("--saves", type=Path, help="Optional PSP save directory or memory-stick backup")
    parser.add_argument("--patches", default="", help="Comma-separated optional patches (see --list-patches)")
    parser.add_argument("--psx-bin", type=Path, help="Japanese Innocent Sin PS1 BIN (SLPS-02100) for uncensored")
    parser.add_argument("--xdelta", type=Path, help="Native xdelta3 executable, if outside PATH")
    parser.add_argument("--pspdecrypt", type=Path, help="Native PSPDecrypt executable, if outside PATH")
    parser.add_argument("--python-decrypt-script", type=Path, help="Trusted local Python EBOOT decryptor (.py)")
    parser.add_argument("--python-decrypt-interpreter", type=Path, help="Python interpreter for --python-decrypt-script")
    parser.add_argument("--jobs", type=int, default=max(1, min(4, os.cpu_count() or 2)))
    args = parser.parse_args()
    if args.list_patches:
        print_patches()
        return 0
    if args.dump is None:
        parser.error("dump is required (or pass --list-patches).")
    if not sys.platform.startswith("linux"):
        parser.error("This installer must run on Linux.")
    if args.jobs < 1:
        parser.error("--jobs must be at least 1.")
    if args.pspdecrypt and args.python_decrypt_script:
        parser.error("Use either --pspdecrypt or --python-decrypt-script, not both.")
    for command in ("cmake", "ninja", "glslangValidator"):
        if not shutil.which(command):
            parser.error(f"{command} is required on PATH.")
    try:
        exe = build(args)
        print(f"Ready: {exe}", flush=True)
        print(f"Launch: cd {shlex.quote(str(exe.parent))} && ./{exe.name}", flush=True)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"Setup failed: {exc}", file=sys.stderr, flush=True)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
