#!/usr/bin/env python3
"""Build Persona 2 PSP games natively on Linux with optional Windows-parity patches."""

from __future__ import annotations

import argparse
import glob
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
from types import SimpleNamespace
import urllib.parse

import p2_mod_loader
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


SDL3_MAX_DOWNLOAD = 128 * 1024 * 1024
SDL3_CONFIG_NAMES = ("SDL3Config.cmake", "sdl3-config.cmake")
SDL3_SOURCES_JSON = SOURCE / "profiles/p2_common/packaging/android/android_sources.json"


def load_sdl3_source_entry() -> dict:
    data = json.loads(SDL3_SOURCES_JSON.read_text(encoding="utf-8-sig"))
    entry = data["sdl_src"]
    if not isinstance(entry, dict) or not {"tag", "url", "sha256"}.issubset(entry):
        raise ValueError("Invalid sdl_src entry in android_sources.json.")
    return entry


def _has_sdl3_config(directory: Path) -> bool:
    return any((directory / name).is_file() for name in SDL3_CONFIG_NAMES)


def detect_system_sdl3(explicit_dir: Path | None = None) -> Path | None:
    if explicit_dir is not None:
        resolved = explicit_dir.resolve()
        if _has_sdl3_config(resolved):
            return resolved
        for sub in ("lib/cmake/SDL3", "lib64/cmake/SDL3", "cmake"):
            candidate = resolved / sub
            if _has_sdl3_config(candidate):
                return candidate
        raise ValueError(f"No SDL3Config.cmake found in {explicit_dir}.")

    candidates: list[Path] = []
    env_sdl = os.environ.get("SDL3_DIR")
    if env_sdl:
        candidates.append(Path(env_sdl))
    for prefix in filter(None, os.environ.get("CMAKE_PREFIX_PATH", "").split(os.pathsep)):
        base = Path(prefix)
        candidates.extend((base, base / "lib/cmake/SDL3", base / "lib64/cmake/SDL3"))

    for pattern in (
        "/usr/lib/*-linux-gnu/cmake/SDL3",
        "/usr/lib64/cmake/SDL3",
        "/usr/lib/cmake/SDL3",
        "/usr/local/lib/cmake/SDL3",
        "/usr/local/lib64/cmake/SDL3",
    ):
        candidates.extend(Path(p) for p in sorted(glob.glob(pattern)))

    for candidate in candidates:
        if _has_sdl3_config(candidate):
            return candidate.resolve()
    return None


def has_linux_display_headers() -> bool:
    return any(
        Path(header).is_file()
        for header in (
            "/usr/include/X11/Xlib.h",
            "/usr/include/wayland-client.h",
            "/usr/local/include/X11/Xlib.h",
            "/usr/local/include/wayland-client.h",
        )
    )


def download_sdl3_source(cache: Path, entry: dict) -> Path:
    tag = str(entry["tag"])
    name = f"SDL3-{tag}.tar.gz"
    target = cache / name
    if target.is_file() and prep.sha256_file(target) == entry["sha256"]:
        return target
    host = urllib.parse.urlsplit(entry["url"]).hostname or ""
    if host != "github.com":
        raise ValueError(f"Unexpected SDL3 download host: {host}")
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".sdl3-dl-", dir=cache) as temporary:
        part = Path(temporary) / name
        with p2_mods.urlopen(
            entry["url"],
            headers={"User-Agent": "Persona2Recompiler/1.2.4"},
            timeout=120,
        ) as stream, part.open("wb") as output:
            total = 0
            while chunk := stream.read(1024 * 1024):
                total += len(chunk)
                if total > SDL3_MAX_DOWNLOAD:
                    raise ValueError("SDL3 source download exceeds the expected size limit.")
                output.write(chunk)
        if prep.sha256_file(part) != entry["sha256"]:
            raise ValueError(f"The {name} download failed its SHA-256 check.")
        os.replace(part, target)
    return target


def _extract_tar_safely(archive: Path, destination: Path) -> None:
    with tarfile.open(archive, "r:gz") as tf:
        if hasattr(tarfile, "data_filter"):
            tf.extractall(destination, filter="data")
            return
        root = destination.resolve()
        for member in tf.getmembers():
            target = (root / member.name).resolve()
            if target != root and root not in target.parents:
                raise ValueError(f"Unsafe archive member path: {member.name}")
        tf.extractall(destination)


def build_sdl3_from_source(work_root: Path, jobs: int, entry: dict | None = None) -> Path:
    info = entry or load_sdl3_source_entry()
    tag = str(info["tag"])
    prefix = work_root / "Toolchain" / f"sdl3-{tag}"
    cmake_dir = prefix / "lib/cmake/SDL3"
    marker = prefix / ".ready"
    if _has_sdl3_config(cmake_dir) and marker.is_file():
        return cmake_dir.resolve()

    if not has_linux_display_headers():
        print(
            "Warning: X11/Wayland development headers were not found under /usr/include. "
            "Install libx11-dev/libwayland-dev (plus audio/Vulkan dev headers) so SDL3 builds with desktop window support.",
            flush=True,
        )

    progress(46, f"Downloading SDL3 {tag} source (system libsdl3-dev not found)")
    archive = download_sdl3_source(work_root / "Downloads", info)
    prefix.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".sdl3-build-", dir=prefix.parent) as temporary:
        stage = Path(temporary)
        src_root = stage / "src"
        bld_root = stage / "build"
        src_root.mkdir()
        _extract_tar_safely(archive, src_root)
        candidates = [p for p in src_root.iterdir() if p.is_dir() and (p / "CMakeLists.txt").is_file()]
        if len(candidates) != 1:
            raise ValueError(f"Unexpected SDL3 {tag} archive layout.")
        progress(47, f"Building SDL3 {tag} from source")
        run([
            "cmake", "-S", candidates[0], "-B", bld_root, "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_INSTALL_PREFIX={prefix}",
            "-DCMAKE_INSTALL_LIBDIR=lib",
            "-DSDL_SHARED=ON",
            "-DSDL_STATIC=OFF",
            "-DSDL_TEST_LIBRARY=OFF",
            "-DSDL_TESTS=OFF",
            "-DSDL_EXAMPLES=OFF",
        ])
        run(["cmake", "--build", bld_root, "-j", jobs])
        run(["cmake", "--install", bld_root])
        if not _has_sdl3_config(cmake_dir):
            raise ValueError(f"SDL3 {tag} installation did not produce {cmake_dir}/SDL3Config.cmake.")
        marker.write_text(info["sha256"] + "\n", encoding="ascii")
    return cmake_dir.resolve()


def ensure_sdl3(
    work_root: Path,
    jobs: int,
    explicit_dir: Path | None = None,
    allow_fallback: bool = True,
) -> tuple[Path | None, bool]:
    found = detect_system_sdl3(explicit_dir)
    if found is not None:
        return found, False
    if not allow_fallback:
        raise ValueError(
            "System libsdl3-dev (SDL3Config.cmake) was not found and --no-sdl3-fallback was set."
        )
    return build_sdl3_from_source(work_root, jobs), True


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
    work_root = args.work.resolve()
    work_root.mkdir(parents=True, exist_ok=True)
    sdl3_dir, built_sdl3 = ensure_sdl3(
        work_root,
        args.jobs,
        getattr(args, "sdl3_dir", None),
        not getattr(args, "no_sdl3_fallback", False),
    )
    if built_sdl3:
        print(f"Using cached SDL3 from source: {sdl3_dir}", flush=True)
    py_script = getattr(args, "python_decrypt_script", None)
    code_mods_dir = getattr(args, "code_mods", None)
    active_mods = p2_mod_loader.discover_mods(code_mods_dir, profile, disc) if code_mods_dir else []
    digest = prep.sha256_file(dump)
    identity = compute_install_id(digest, options, py_script)
    if active_mods:
        mods_digest = p2_mod_loader.compute_mods_digest(active_mods)
        identity = hashlib.sha256(f"{identity}|mods|{mods_digest}".encode()).hexdigest()[:16]
    install = work_root / f"{profile}-{identity}"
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
        build_args.work = work_root
        build_args.sdl3_dir = sdl3_dir
        build_args.active_code_mods = active_mods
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
    if options or getattr(args, "hd_pack", None):
        install_visuals(SimpleNamespace(work=work_root, hd_pack=getattr(args, "hd_pack", None)), options, game)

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

    code_mods = getattr(args, "active_code_mods", []) or []
    if code_mods:
        progress(62, f"Applying {len(code_mods)} build-time code mod(s)")
        generated = p2_mod_loader.stage_modded_generated(generated, install / "generated-modded", code_mods)

    progress(66, "Building the Linux game")
    sdl_flags: list[str] = []
    sdl3_dir = getattr(args, "sdl3_dir", None)
    if sdl3_dir is not None:
        sdl3_path = Path(sdl3_dir).resolve()
        sdl_flags.append(f"-DSDL3_DIR={sdl3_path}")
        if sdl3_path.name == "SDL3" and sdl3_path.parent.name == "cmake":
            lib_dir = sdl3_path.parents[1]
            prefix_dir = sdl3_path.parents[2]
            sdl_flags.append(f"-DCMAKE_PREFIX_PATH={prefix_dir}")
            if not str(lib_dir).startswith("/usr/"):
                sdl_flags.append(f"-DCMAKE_BUILD_RPATH={lib_dir}")
    opt_override = getattr(args, "opt_level", None)
    opt_level = opt_override if opt_override is not None else ("1" if profile == "p2ep" else "0")
    run(["cmake", "-S", SOURCE, "-B", build_dir, *common, f"-DPSPRECOMP_PROFILE={profile}",
         f"-D{profile.upper()}_GENERATED_DIR={generated}", *sdl_flags, f"-DPSPRECOMP_GENERATED_OPT_LEVEL={opt_level}",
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
    parser.add_argument("--hd-pack", type=Path, help="Local PPSSPP HD texture pack (.zip or folder)")
    parser.add_argument("--code-mods", type=Path, help="Optional folder containing p2mod.json code mods (trusted local C++)")
    parser.add_argument("--opt-level", choices=("0", "1", "2"), help="Override generated C++ optimization level")
    parser.add_argument("--sdl3-dir", type=Path, help="Optional folder containing SDL3Config.cmake")
    parser.add_argument(
        "--no-sdl3-fallback",
        action="store_true",
        help="Fail instead of downloading and building pinned SDL3 3.4.16 when system libsdl3-dev is absent",
    )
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
