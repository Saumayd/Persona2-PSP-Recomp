#!/usr/bin/env python3
"""Prepare a user-supplied Persona 2 PSP ISO for psp_analyze / psp_recomp.

Reuses Yakumo's ISO9660 walker (profiles/mhp3rd/tools/extract_iso.py), parses
PARAM.SFO to verify DISC_ID, extracts SYSDIR executables and USRDIR assets
(explicitly skipping UMD Install Data blobs), and decrypts EBOOT.BIN via an
external pspdecrypt executable.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]
MHP3RD_TOOLS = REPO_ROOT / "profiles" / "mhp3rd" / "tools"
sys.path.insert(0, str(MHP3RD_TOOLS))

import extract_iso  # noqa: E402


EXPECTED_DISC_IDS = {
    "p2is": {"ULUS-10584", "ULES-01511", "NPJH-50393", "ULJM-05759"},
    "p2ep": {"NPJH-50581", "ULJM-06081"},
    "p1": {"ULUS-10432"},
}

INSTALL_DATA_MARKERS = ("install", "instdata", "install.dat")


def parse_param_sfo(data: bytes) -> dict[str, str | int]:
    if len(data) < 20 or data[:4] != b"\x00PSF":
        raise ValueError("Invalid PARAM.SFO magic (expected \\x00PSF)")
    key_table_off, data_table_off, count = struct.unpack_from("<III", data, 8)
    result: dict[str, str | int] = {}
    for i in range(count):
        entry_off = 20 + i * 16
        k_off, fmt, used_len, _max_len, v_off = struct.unpack_from("<HHIII", data, entry_off)
        k_start = key_table_off + k_off
        k_end = data.index(b"\x00", k_start)
        key = data[k_start:k_end].decode("utf-8", errors="replace")
        v_start = data_table_off + v_off
        raw = data[v_start : v_start + used_len]
        if fmt == 0x0404 and len(raw) >= 4:
            result[key] = struct.unpack_from("<I", raw, 0)[0]
        else:
            result[key] = raw.rstrip(b"\x00").decode("utf-8", errors="replace")
    return result


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fp:
        for chunk in iter(lambda: fp.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def find_pspdecrypt(explicit: str | None) -> Path | None:
    if explicit:
        p = Path(explicit)
        return p if p.is_file() else None
    env = os.environ.get("PSPDECRYPT_EXE")
    if env and Path(env).is_file():
        return Path(env)
    for candidate in (
        REPO_ROOT.parent / "deps" / "pspdecrypt" / "pspdecrypt.exe",
        Path.home() / "Projects" / "deps" / "pspdecrypt" / "pspdecrypt.exe",
    ):
        if candidate.is_file():
            return candidate
    on_path = shutil.which("pspdecrypt") or shutil.which("pspdecrypt.exe")
    return Path(on_path) if on_path else None


def is_install_data_path(iso_path: str) -> bool:
    lower = iso_path.lower()
    return any(marker in lower for marker in INSTALL_DATA_MARKERS)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Prepare Persona 2 PSP ISO for static recompilation.")
    parser.add_argument("--profile", required=True, choices=sorted(EXPECTED_DISC_IDS))
    parser.add_argument("--iso", required=True, help="Path to legal Persona 2 PSP ISO image")
    parser.add_argument("--pspdecrypt", default=None, help="Path to external pspdecrypt executable")
    parser.add_argument("--extract-usrdir", action="store_true", help="Also extract USRDIR (.cpk/.at3) skipping Install Data")
    parser.add_argument("--copy-iso", action="store_true", help="Copy disc.iso instead of hardlinking/referencing")
    args = parser.parse_args(argv)

    iso_path = Path(args.iso).resolve()
    if not iso_path.is_file():
        print(f"error: ISO not found: {iso_path}", file=sys.stderr)
        return 1

    profile_dir = REPO_ROOT / "profiles" / args.profile
    game_dir = profile_dir / "game"
    sysdir = game_dir / "PSP_GAME" / "SYSDIR"
    ms0_savedata = game_dir / "ms0" / "PSP" / "SAVEDATA"
    game_dir.mkdir(parents=True, exist_ok=True)
    ms0_savedata.mkdir(parents=True, exist_ok=True)

    # 1. Extract PARAM.SFO + SYSDIR (EBOOT.BIN & any PRXs) using Yakumo's ISO walker
    rc = extract_iso.main(
        ["extract_iso.py", str(iso_path), str(game_dir), "/PSP_GAME/PARAM.SFO", "/PSP_GAME/SYSDIR"]
    )
    if rc != 0:
        return rc

    sfo_path = game_dir / "PSP_GAME" / "PARAM.SFO"
    if not sfo_path.is_file():
        print("error: /PSP_GAME/PARAM.SFO missing from ISO", file=sys.stderr)
        return 1

    sfo = parse_param_sfo(sfo_path.read_bytes())
    disc_id = str(sfo.get("DISC_ID", "")).strip()
    normalized_disc_id = disc_id.replace("-", "")
    title = str(sfo.get("TITLE", "")).strip()
    print(f"Detected PARAM.SFO -> DISC_ID={disc_id!r}, TITLE={title!r}")
    expected_norm = {x.replace("-", "") for x in EXPECTED_DISC_IDS[args.profile]}
    if normalized_disc_id not in expected_norm:
        print(
            f"warning: DISC_ID {disc_id!r} not in expected set {sorted(EXPECTED_DISC_IDS[args.profile])}",
            file=sys.stderr,
        )

    eboot_bin = sysdir / "EBOOT.BIN"
    if not eboot_bin.is_file():
        print(f"error: missing {eboot_bin}", file=sys.stderr)
        return 1
    print(f"Encrypted EBOOT.BIN SHA-256: {sha256_file(eboot_bin)}")

    # 2. Decrypt EBOOT.BIN -> game/EBOOT.ELF
    eboot_elf = game_dir / "EBOOT.ELF"
    magic = eboot_bin.read_bytes()[:4]
    if magic == b"\x7fELF":
        shutil.copy2(eboot_bin, eboot_elf)
        print(f"EBOOT.BIN is already plaintext ELF -> copied to {eboot_elf}")
    else:
        pspdec = find_pspdecrypt(args.pspdecrypt)
        if not pspdec:
            print(
                "error: EBOOT.BIN is encrypted (~PSP) and pspdecrypt was not found. "
                "Pass --pspdecrypt <path> or decrypt manually to game/EBOOT.ELF.",
                file=sys.stderr,
            )
            return 1
        cmd = [str(pspdec), "-o", str(eboot_elf), str(eboot_bin)]
        print("Running:", " ".join(cmd))
        res = subprocess.run(cmd, check=False)
        if res.returncode != 0 or not eboot_elf.is_file():
            print("error: pspdecrypt failed to produce EBOOT.ELF", file=sys.stderr)
            return 1
        if eboot_elf.read_bytes()[:4] != b"\x7fELF":
            print("error: decrypted output is not a valid ELF32 image", file=sys.stderr)
            return 1
    print(f"Decrypted EBOOT.ELF SHA-256: {sha256_file(eboot_elf)}")

    # 3. Optionally extract USRDIR assets (skipping encrypted UMD Install Data)
    if args.extract_usrdir:
        tmp_entries: list[str] = []
        with iso_path.open("rb") as img:
            primary = extract_iso.read_sectors(img, 16, extract_iso.SECTOR)
            root = primary[156:190]
            extract_iso.walk(img, root, "", lambda p, _l, _s: tmp_entries.append(p))
        usr_targets = [
            p for p in tmp_entries if p.startswith("/PSP_GAME/USRDIR/") and not is_install_data_path(p)
        ]
        skipped = [p for p in tmp_entries if p.startswith("/PSP_GAME/USRDIR/") and is_install_data_path(p)]
        if skipped:
            print(f"Skipping {len(skipped)} UMD Install Data entries: {skipped}")
        if usr_targets:
            extract_iso.main(["extract_iso.py", str(iso_path), str(game_dir), *usr_targets])

    # 4. Place disc.iso reference
    disc_dest = game_dir / "disc.iso"
    if not disc_dest.exists():
        if args.copy_iso:
            shutil.copy2(iso_path, disc_dest)
        else:
            try:
                os.link(iso_path, disc_dest)
            except OSError:
                shutil.copy2(iso_path, disc_dest)
    print(f"Prepared {args.profile} game workspace in: {game_dir}")
    return 0


if __name__ == "__main__":
    # Disc titles can be Japanese; never let a non-UTF-8 console (e.g. cp1252) abort preparation.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="backslashreplace")
    raise SystemExit(main(sys.argv[1:]))
