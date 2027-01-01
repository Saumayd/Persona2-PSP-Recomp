#!/usr/bin/env python3
"""Package reproducible Linux CLI, portable Desktop, and optional .deb archives."""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = Path(__file__).resolve().parents[4]
PACKAGING = Path(__file__).resolve().parent
FORBIDDEN_EXTS = {".iso", ".cso", ".elf", ".edat", ".sav", ".pbp", ".prx", ".mp4", ".exe", ".dll"}
FORBIDDEN_NAMES = {"DATA.BIN", "EBOOT.BIN", "generated_registry.cpp"}


def write_sha256(path: Path) -> Path:
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    sha_path = path.with_name(path.name + ".sha256")
    sha_path.write_text(f"{digest}  {path.name}\n", encoding="ascii")
    return sha_path


def git_source_tar(ref: str, target_dir: Path) -> None:
    archive = target_dir / "src.tar"
    subprocess.run(
        ["git", "-C", str(ROOT), "archive", "--format=tar", "-o", str(archive), ref,
         "--", ".", ":(exclude)site/assets/alpha-video.mp4"],
        check=True,
    )
    with tarfile.open(archive, "r:") as tf:
        if hasattr(tarfile, "data_filter"):
            tf.extractall(target_dir / "source", filter="data")
        else:
            tf.extractall(target_dir / "source")
    archive.unlink()


def assert_clean_tree(source_dir: Path) -> None:
    for item in source_dir.rglob("*"):
        if not item.is_file():
            continue
        if item.suffix.lower() in FORBIDDEN_EXTS or item.name in FORBIDDEN_NAMES or (
            item.name.startswith("generated_unit_") and item.name.endswith(".cpp")
        ):
            raise ValueError(f"Unexpected binary or game data in Linux release stage: {item}")


def make_tar_gz(folder: Path, prefix: str, out_path: Path) -> None:
    with tarfile.open(out_path, "w:gz") as tf:
        for item in sorted(folder.rglob("*")):
            rel = item.relative_to(folder).as_posix()
            arcname = f"{prefix}/{rel}"
            info = tf.gettarinfo(str(item), arcname=arcname)
            info.uid = 0
            info.gid = 0
            info.uname = "root"
            info.gname = "root"
            info.mtime = 1700000000
            if item.is_file():
                if rel in {"Persona 2 Recompiler", "profiles/p2_common/tools/build_linux.py",
                           "profiles/p2_common/tools/linux_app.py", "profiles/p2_common/tools/linux_pspdecrypt.py"}:
                    info.mode = 0o755
                with item.open("rb") as fh:
                    tf.addfile(info, fh)
            elif item.is_dir():
                info.mode = 0o755
                tf.addfile(info)


def build_deb(stage_root: Path, deb_version: str, out_path: Path) -> None:
    if not shutil.which("dpkg-deb"):
        raise RuntimeError("dpkg-deb is required to build the .deb package.")
    with tempfile.TemporaryDirectory(prefix="p2-deb-") as tmp:
        pkg = Path(tmp) / "pkg"
        app_dir = pkg / "opt/persona2-recompiler"
        bin_dir = pkg / "usr/bin"
        desktop_dir = pkg / "usr/share/applications"
        icon_dir = pkg / "usr/share/icons/hicolor/scalable/apps"
        debian_dir = pkg / "DEBIAN"
        for d in (app_dir.parent, bin_dir, desktop_dir, icon_dir, debian_dir):
            d.mkdir(parents=True, exist_ok=True)
        shutil.copytree(stage_root, app_dir, dirs_exist_ok=False)
        launcher_exec = app_dir / "Persona 2 Recompiler"
        launcher_exec.chmod(0o755)
        for rel in ("profiles/p2_common/tools/build_linux.py",
                    "profiles/p2_common/tools/linux_app.py",
                    "profiles/p2_common/tools/linux_pspdecrypt.py"):
            (app_dir / rel).chmod(0o755)

        wrapper = bin_dir / "persona2-recompiler"
        wrapper.write_text('#!/bin/sh\nexec "/opt/persona2-recompiler/Persona 2 Recompiler" "$@"\n', encoding="utf-8")
        wrapper.chmod(0o755)

        desktop = desktop_dir / "persona2-recompiler.desktop"
        desktop.write_text(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Persona 2 Recompiler\n"
            "Comment=Build Persona 2: Innocent Sin and Eternal Punishment from your PSP ISO\n"
            "Exec=/usr/bin/persona2-recompiler\n"
            "Icon=persona2-recompiler\n"
            "Categories=Game;Utility;\n"
            "Terminal=false\n",
            encoding="utf-8",
        )
        icon_src = stage_root / "site/assets/emblem.svg"
        if icon_src.is_file():
            shutil.copy2(icon_src, icon_dir / "persona2-recompiler.svg")

        control = debian_dir / "control"
        control.write_text(
            "Package: persona2-recompiler\n"
            f"Version: {deb_version}\n"
            "Section: games\n"
            "Priority: optional\n"
            "Architecture: amd64\n"
            "Maintainer: Saumayd <Saumayd@users.noreply.github.com>\n"
            "Depends: python3 (>= 3.10), python3-tk, build-essential, cmake (>= 3.20), ninja-build, "
            "libavcodec-dev, libavutil-dev, glslang-tools, xdg-utils, git, "
            "libssl-dev, zlib1g-dev, ca-certificates\n"
            "Recommends: libsdl3-dev, libx11-dev, libxext-dev, libxrandr-dev, libxcursor-dev, "
            "libxi-dev, libxfixes-dev, libxss-dev, libwayland-dev, libxkbcommon-dev, "
            "libasound2-dev, libpulse-dev, libvulkan-dev, "
            "xdelta3, p7zip-full | 7zip | libarchive-tools, python3-pycryptodome\n"
            "Homepage: https://github.com/Saumayd/Persona2-PSP-Recomp\n"
            "Description: Persona 2 (PSP) native Linux recompiler and launcher\n"
            " Builds Persona 2: Innocent Sin and Eternal Punishment from user-supplied\n"
            " PSP ISO dumps with FSR 1.0, 6 AA modes, HD textures, French v1.2.1,\n"
            " optional restoration, cheats, Auto-Save, and automatic SDL3 3.4.16 fallback.\n",
            encoding="utf-8",
        )
        subprocess.run(["dpkg-deb", "--build", "--root-owner-group", str(pkg), str(out_path)], check=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default="v1.2.3", help="Release version label (e.g. v1.2.3)")
    parser.add_argument("--ref", default="HEAD", help="Git ref to archive")
    parser.add_argument("--out", type=Path, required=True, help="Output directory")
    parser.add_argument("--deb", action="store_true", help="Also build an amd64 .deb via dpkg-deb")
    args = parser.parse_args()

    out_dir = args.out.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    ver = args.version
    deb_ver = ver.lstrip("v")

    with tempfile.TemporaryDirectory(prefix="p2-linux-pkg-") as tmp:
        stage = Path(tmp)
        git_source_tar(args.ref, stage)
        source = stage / "source"
        assert_clean_tree(source)

        cli_tar = out_dir / f"Persona2-PSP-Recompiler-linux-{ver}.tar.gz"
        make_tar_gz(source, f"Persona2-PSP-Recompiler-linux-{ver}", cli_tar)
        write_sha256(cli_tar)

        desktop_stage = stage / "desktop"
        shutil.copytree(source, desktop_stage)
        launcher = desktop_stage / "Persona 2 Recompiler"
        shutil.copy2(PACKAGING / "Persona 2 Recompiler", launcher)
        # Ensure LF line endings for POSIX shell launcher even when packaged from Windows.
        launcher.write_bytes(launcher.read_bytes().replace(b"\r\n", b"\n"))
        shutil.copy2(PACKAGING / "START-HERE.txt", desktop_stage / "START-HERE.txt")

        desktop_tar = out_dir / f"Persona2-Linux-Desktop-{ver}.tar.gz"
        make_tar_gz(desktop_stage, f"Persona2-Linux-Desktop-{ver}", desktop_tar)
        write_sha256(desktop_tar)

        if args.deb:
            deb_path = out_dir / f"Persona2-Linux-Desktop-{ver}-amd64.deb"
            build_deb(desktop_stage, deb_ver, deb_path)
            write_sha256(deb_path)

    for artifact in sorted(out_dir.iterdir()):
        print(f"{artifact.name} ({artifact.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
