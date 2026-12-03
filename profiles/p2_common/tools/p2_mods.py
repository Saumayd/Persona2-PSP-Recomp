#!/usr/bin/env python3
"""Download and install opt-in Persona 2 content from the original authors."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import urllib.parse
import zipfile
import webbrowser
from dataclasses import dataclass
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[3]
EP_PACK = "https://forums.ppsspp.org/showthread.php?tid=28838"
ALLOWED_DOWNLOAD_HOSTS = {"gamebanana.com", "forums.ppsspp.org"}
MAX_DOWNLOAD = 512 * 1024 * 1024
MAX_EXTRACTED = 2 * 1024 * 1024 * 1024
IMAGE_EXTENSIONS = {".png", ".jpg", ".jpeg", ".bmp"}


@dataclass(frozen=True)
class Mod:
    profile: str
    kind: str
    title: str
    file_id: int = 0
    size: int = 0
    checksum: str = ""


MODS = {
    "458681": Mod("p2is", "dlc", "Climax Theatre DLC enabler", 1079944, 753303,
                  "01945e29153f15c2ef8bd4b4c75d1c4d77d4345575024fecfec06ff1a55676e4"),
    "308752": Mod("p2is", "textures", "HD UI", 1657618, 185005952,
                  "8d029473e9ce37154f209ef2c7d7d9c7dfed9342f03600157cdf45c42545ce8b"),
    "451629": Mod("p2is", "textures", "HD UI Portrait Edits", 1184812, 23844846,
                  "1189f1a227cbe00fc183b927dc7d6d262fd440944e52d20eba1e7f549e1fb518"),
    "376821": Mod("p2is", "textures", "Modern HD button prompts", 797406, 935784,
                  "43375e2d7c7683b6ec369825e80139e7645e07a84194f382d6d2ac0f31c290c3"),
    "ep-ppsspp": Mod("p2ep", "textures", "PPSSPP UI Upscale v0.50"),
    "489695": Mod("p2ep", "textures", "Modern Controller Button Prompts", 1122017, 341397,
                  "5dd32a374efb8c8126a91fdeb9cd666495fd3f5a2cf285c2adedd8ca688b92fe"),
    "420385": Mod("p2ep", "movie", "HD opening", 915221, 13144162,
                  "2f9d3c7b8b0e505471a08097d27742e268af7ff5dff0bd6af464317a83b95a43"),
}
DISC_IDS = {"p2is": "ULUS10584", "p2ep": "NPJH50581"}
VISUAL_EDITIONS = {"p2is": {"ULUS10584"}, "p2ep": {"NPJH50581", "ULJM06081"}}


def urlopen(url: str):
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme != "https" or parsed.hostname not in ALLOWED_DOWNLOAD_HOSTS:
        raise ValueError(f"Refusing network request to unapproved URL: {url}")
    request = urllib.request.Request(url, headers={"User-Agent": "Persona2Recomp-ModInstaller/1.0"})
    return urllib.request.urlopen(request, timeout=45)


def ensure_within_root(path: Path, root: Path, label: str) -> Path:
    resolved_path = path.resolve(strict=True)
    resolved_root = root.resolve(strict=True)
    if resolved_path != resolved_root and resolved_root not in resolved_path.parents:
        raise ValueError(f"{label} must be inside {resolved_root}")
    return resolved_path


def verify_archive(mod: Mod, path: Path) -> None:
    if path.stat().st_size != mod.size:
        raise ValueError("The archive does not match the verified GameBanana file size.")
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != mod.checksum:
            raise ValueError("The archive does not match the verified GameBanana SHA-256.")


def fetch_gamebanana(mod_id: str, target: Path) -> None:
    mod = MODS[mod_id]
    with urlopen(f"https://gamebanana.com/apiv11/Mod/{mod_id}/ProfilePage") as response:
        details = json.loads(response.read(2 * 1024 * 1024))
    entry = next((f for f in details["_aFiles"] if f["_idRow"] == mod.file_id), None)
    url = f"https://gamebanana.com/dl/{mod.file_id}"
    if (not entry or entry.get("_sDownloadUrl") != url or entry.get("_nFilesize") != mod.size
            or entry.get("_bIsArchived") or not 0 < mod.size <= MAX_DOWNLOAD):
        raise ValueError("The verified GameBanana file is no longer available.")
    digest = hashlib.sha256()
    received = 0
    with urlopen(url) as response, target.open("xb") as output:
        for chunk in iter(lambda: response.read(1024 * 1024), b""):
            received += len(chunk)
            if received > mod.size:
                raise ValueError("The download exceeded the expected size.")
            digest.update(chunk)
            output.write(chunk)
    if received != mod.size or digest.hexdigest() != mod.checksum:
        raise ValueError("The download did not match the verified GameBanana file.")


def zip_path(name: str) -> PurePosixPath:
    path = PurePosixPath(name.replace("\\", "/"))
    if path.is_absolute() or not path.parts or any(
        part in {".", ".."} or part.endswith((" ", ".")) or any(c in part for c in ':<>|?*"')
        or re.fullmatch(r"(?i:CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])", part.split(".")[0])
        for part in path.parts
    ):
        raise ValueError(f"Unsupported archive path: {name}")
    return path


def extract_archive(archive: Path, target: Path, *, verified_7z: bool = False) -> None:
    target.mkdir()
    if verified_7z:
        # The only 7z used here is the portrait archive pinned above by SHA-256.
        subprocess.run(["tar", "-xf", str(archive), "-C", str(target)], check=True)
        return
    with zipfile.ZipFile(archive) as package:
        infos = package.infolist()
        if len(infos) > 50000 or sum(info.file_size for info in infos) > MAX_EXTRACTED:
            raise ValueError("Archive exceeds the supported extraction size.")
        for info in infos:
            path = target.joinpath(*zip_path(info.filename).parts)
            if info.is_dir():
                path.mkdir(parents=True, exist_ok=True)
            elif (info.external_attr >> 16) & 0o170000 not in (0, 0o100000):
                raise ValueError(f"Unsupported archive member: {info.filename}")
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                with package.open(info) as source, path.open("xb") as output:
                    shutil.copyfileobj(source, output)


def pack_roots(source: Path, profile: str) -> list[Path]:
    if (source / "textures.ini").is_file():
        return [source]
    title_roots = sorted(p for p in source.rglob("*") if p.is_dir() and p.name.upper() == DISC_IDS[profile])
    if title_roots:
        return title_roots
    return sorted({p.parent for p in source.rglob("textures.ini")})


def select_pack(source: Path, profile: str, variant: str | None) -> Path:
    options = pack_roots(source, profile)
    choices = {p.relative_to(source).as_posix(): p for p in options}
    if variant in choices:
        return choices[variant]
    if variant is None and len(options) == 1:
        return options[0]
    if not options:
        raise ValueError("No recognized texture pack in the archive.")
    raise ValueError("Choose a --variant from:\n  " + "\n  ".join(choices))


def stage_textures(source: Path, destination: Path, mod_id: str) -> None:
    count = 0
    for path in source.rglob("*"):
        if not path.is_file() or path.is_symlink():
            continue
        if path.suffix.lower() not in IMAGE_EXTENSIONS and path.name.lower() != "textures.ini":
            continue
        relative = path.relative_to(source)
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, target)
        count += path.suffix.lower() in IMAGE_EXTENSIONS
    if not count:
        raise ValueError(f"{mod_id} contains no supported textures.")


def install_mod(mod_id: str, game_dir: Path, variant: str | None = None, source: Path | None = None) -> None:
    mod = MODS[mod_id]
    if not (game_dir / "disc.iso").is_file():
        raise ValueError("Prepare the game before installing mods.")
    # Texture packs are keyed to a specific PSP release. DLC has its own ISO support.
    from prepare_p2_iso import iso_disc_id
    disc_id = iso_disc_id(game_dir / "disc.iso")
    if mod.kind != "dlc" and disc_id not in VISUAL_EDITIONS[mod.profile]:
        raise ValueError(f"This mod targets {DISC_IDS[mod.profile]}, but the prepared disc is {disc_id}.")
    if mod.kind == "dlc" and disc_id not in {"ULUS10584", "ULES01557"}:
        raise ValueError("Climax Theatre enabler requires a clean North American or European Innocent Sin ISO.")
    mods_dir = game_dir / "mods"
    target = mods_dir / mod_id
    if target.exists():
        raise ValueError(f"{mod.title} is already installed. Remove it before selecting a different variant.")
    if mod_id == "451629" and not (mods_dir / "308752" / "textures.ini").is_file():
        raise ValueError("Install Innocent Sin HD UI (308752) first. The portrait edits reuse its texture mappings.")
    if not mod.file_id and source is None:
        raise ValueError(f"Download the author's archive at {EP_PACK}, then use --archive <ZIP> or <extracted folder>.")
    # The picker and --archive select a local input, commonly in Downloads.
    # Installation always writes under mods_dir, through a temporary staging directory.
    if source is not None:
        source = source.resolve(strict=True)
        source = ensure_within_root(source, Path.home(), "Archive path")
    mods_dir.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".install-", dir=mods_dir) as temporary:
        work = Path(temporary)
        extracted = work / "extracted"
        if mod.file_id:
            archive = source or work / "download"
            if source is None:
                fetch_gamebanana(mod_id, archive)
            else:
                verify_archive(mod, archive)
            extract_archive(archive, extracted, verified_7z=mod_id == "451629")
        elif source.is_dir():
            source = ensure_within_root(source.resolve(strict=True), Path.home(), "Archive path")
            extracted = source
        else:
            extract_archive(source, extracted)
        stage = work / "ready"
        stage.mkdir()
        if mod.kind == "textures":
            stage_textures(select_pack(extracted, mod.profile, variant), stage, mod_id)
        elif mod.kind == "movie":
            base = extracted.resolve(strict=True)
            try:
                movie = ensure_within_root(extracted / "F0141.pmf", base, "Movie path")
            except ValueError as exc:
                raise ValueError("The opening archive contains an invalid movie path.") from exc
            with movie.open("rb") as stream:
                if stream.read(4) != b"PSMF":
                    raise ValueError("The opening archive does not contain a PSP movie.")
            shutil.copy2(movie, stage / "F0141.pmf")
        else:
            if not archive.is_file():
                raise ValueError("The DLC archive path must be a regular file.")
            if archive.suffix.lower() != ".zip":
                raise ValueError("The DLC archive must be a .zip file.")
            if mod.size and mod.checksum:
                verify_archive(mod, archive)
            shutil.copy2(archive, stage / "patcher.zip")
        stage.rename(target)
    print(f"Installed {mod.title}: {target}")


def apply_theatre(game_dir: Path, clean_iso: Path, quests: Path | None, temporary: Path) -> tuple[Path, Path | None]:
    """Prepare with the author's patcher only when setup explicitly selects DLC."""
    from prepare_p2_iso import iso_disc_id
    disc_id = iso_disc_id(clean_iso)
    if disc_id not in {"ULUS10584", "ULES01557"}:
        raise ValueError("Climax Theatre requires a clean ULUS-10584 or ULES-01557 ISO.")
    files = ["PARAM.PBP", *(f"quest{i:02}.EDAT" for i in range(1, 9))]
    quests_root: Path | None = None
    if quests is not None:
        quests_root = quests.resolve(strict=True)
        if not all((quests_root / name).is_file() for name in files):
            raise ValueError("Select the original NPJH50329 quest folder containing PARAM.PBP and quest01–08.EDAT.")
    installed = game_dir / "mods" / "458681"
    archive = installed / "patcher.zip"
    if not archive.is_file():
        raise ValueError("Install GameBanana mod 458681 first.")
    if os.name != "nt":
        raise ValueError("The original Climax Theatre patcher requires Windows.")
    verify_archive(MODS["458681"], archive)
    extracted = temporary / "patcher"
    extract_archive(archive, extracted)
    work = extracted / "is_dlc_patcher_v3"
    target = work / "P2IS_modded.iso"
    output = work / "quests"
    inputs = [str(quests_root / name) for name in files[1:]] if quests_root is not None else []
    subprocess.run([str(work / "patcher.exe"), str(clean_iso), *inputs],
                   cwd=work, stdin=subprocess.DEVNULL, timeout=600, check=True)
    if not target.is_file() or iso_disc_id(target) != disc_id:
        raise ValueError("The patcher did not produce a matching ISO.")
    if quests_root is None:
        return target, None
    if not all((output / name).is_file() and (output / name).stat().st_size for name in files[1:]):
        raise ValueError("The patcher did not produce the eight translated quests.")
    shutil.copy2(quests_root / files[0], output / files[0])
    return target, output


def show_manager(profile: str) -> None:
    import queue
    import threading
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk

    root = tk.Tk()
    root.title("Persona 2 Optional Mods")
    frame = ttk.Frame(root, padding=16)
    frame.grid()
    game_dir = ROOT / "profiles" / profile / "game"
    catalog = {mod.title: key for key, mod in MODS.items() if mod.profile == profile}
    selection = ttk.Combobox(frame, state="readonly", values=list(catalog), width=43)
    selection.grid(row=0, columnspan=3, sticky="ew")
    selection.current(0)
    status = tk.StringVar()
    ttk.Label(frame, textvariable=status, wraplength=430).grid(row=2, columnspan=3, sticky="w", pady=(8, 0))
    results = queue.Queue()

    def refresh(_event=None):
        installed = (game_dir / "mods" / catalog[selection.get()]).exists()
        status.set("Installed. Restart the game after changing mods." if installed else "Available to install.")
        install_button.state(["disabled" if installed else "!disabled"])
        remove_button.state(["!disabled" if installed else "disabled"])

    def source_page():
        key = catalog[selection.get()]
        webbrowser.open(f"https://gamebanana.com/mods/{key}" if MODS[key].file_id else EP_PACK)

    def install_selected():
        key = catalog[selection.get()]
        path = None
        if not MODS[key].file_id:
            path = filedialog.askopenfilename(title="Select the ZIP downloaded from the PPSSPP forum",
                                              filetypes=[("ZIP archives", "*.zip")])
            if not path:
                return
        selection.state(["disabled"])
        install_button.state(["disabled"])
        remove_button.state(["disabled"])
        status.set("Downloading and installing…" if path is None else "Importing texture pack…")

        def run(variant=None):
            try:
                install_mod(key, game_dir, variant, Path(path) if path else None)
                results.put("")
            except (OSError, ValueError, KeyError, zipfile.BadZipFile, subprocess.SubprocessError) as exc:
                results.put(str(exc))

        def poll():
            try:
                result = results.get_nowait()
            except queue.Empty:
                root.after(150, poll)
                return
            if result.startswith("Choose a --variant from:"):
                variants = result.splitlines()[1:]
                variant = simpledialog.askinteger("Texture variant",
                    "\n".join(f"{index}. {name.strip()}" for index, name in enumerate(variants, 1)),
                    minvalue=1, maxvalue=len(variants), parent=root)
                if variant is not None:
                    thread(variants[variant - 1].strip())
                    return
            elif result:
                messagebox.showerror("Optional mods", result)
            elif MODS[key].kind == "dlc":
                messagebox.showinfo("Climax Theatre", "The patch is downloaded. Follow the Climax Theatre steps "
                                    "in the shared setup guide to patch your ISO and rebuild the game.")
            selection.state(["!disabled"])
            refresh()

        def thread(variant=None):
            threading.Thread(target=run, args=(variant,), daemon=True).start()
            root.after(150, poll)

        thread()

    def remove_selected():
        key = catalog[selection.get()]
        if messagebox.askyesno("Optional mods", f"Remove {MODS[key].title} from this workspace?"):
            try:
                shutil.rmtree(game_dir / "mods" / key)
                refresh()
            except OSError as exc:
                messagebox.showerror("Optional mods", str(exc))

    ttk.Button(frame, text="Source page", command=source_page).grid(row=1, column=0, sticky="ew", pady=(8, 0))
    install_button = ttk.Button(frame, text="Install", command=install_selected)
    install_button.grid(row=1, column=1, sticky="ew", pady=(8, 0))
    remove_button = ttk.Button(frame, text="Remove", command=remove_selected)
    remove_button.grid(row=1, column=2, sticky="ew", pady=(8, 0))
    selection.bind("<<ComboboxSelected>>", refresh)
    refresh()
    root.mainloop()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-dir", type=Path, help="Override the prepared workspace")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="List all optional mods")
    manager = commands.add_parser("manager", help="Open the optional mods window")
    manager.add_argument("profile", choices=DISC_IDS)
    install = commands.add_parser("install")
    install.add_argument("mod_id", choices=MODS)
    install.add_argument("--archive", type=Path, help="Use a previously downloaded archive or a PPSSPP pack folder")
    install.add_argument("--variant", help="Exact relative path printed when an archive contains multiple variants")
    remove = commands.add_parser("remove")
    remove.add_argument("mod_id", choices=MODS)
    args = parser.parse_args()
    if args.command == "manager":
        show_manager(args.profile)
        return 0
    if args.command == "list":
        for key, mod in MODS.items():
            print(f"{key:10s} {mod.profile.upper()}  {mod.title}")
        return 0
    mod = MODS[args.mod_id]
    game_dir = (args.game_dir or ROOT / "profiles" / mod.profile / "game").resolve()
    try:
        if args.command == "remove":
            shutil.rmtree(game_dir / "mods" / args.mod_id)
        else:
            archive = args.archive.resolve(strict=True) if args.archive else None
            if archive is not None:
                archive = ensure_within_root(archive, Path.home(), "Archive path")
            install_mod(args.mod_id, game_dir, args.variant, archive)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, subprocess.SubprocessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
