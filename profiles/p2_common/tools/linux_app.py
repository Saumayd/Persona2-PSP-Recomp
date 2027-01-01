#!/usr/bin/env python3
"""Linux desktop front end for the Persona 2 PSP recompiler (Windows v1.2.2 feature parity)."""

from __future__ import annotations

import json
import os
from pathlib import Path
import queue
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
import urllib.request
import webbrowser
import zipfile

APP_VERSION = (1, 2, 2)
MIN_RECOMMENDED_FREE_BYTES = 10 * 1024 * 1024 * 1024

import build_linux as builder
import p2_mods

HERE = Path(__file__).resolve().parent
WORK = Path.home() / ".local/share/Persona2Recompiler/LinuxDesktop"
TITLES = {"p2is": "Innocent Sin", "p2ep": "Eternal Punishment"}
BG, PANEL, CARD_ON, CARD_OFF, INK, DIM, MUTED, RED = (
    "#14151d", "#21232f", "#262c3d", "#1a1d27", "#faf8f5", "#c1c3d4", "#8a90a6", "#ae2047"
)

# (key, title, supported_tags, short_description, windows_only)
PATCH_CATALOG = [
    ("french", "French translation (v1.2.1)", "ULES01557",
     "Translates the game into French (Grimoire du Cœur). Requires xdelta3.", False),
    ("uncensored", "Uncensored (JP PS1 BIN)", "ULUS10584",
     "Restores censored dialogue, labels, symbols and one portrait from your JP PS1 disc (SLPS-02100).", False),
    ("undub", "Japanese voices (undub)", "ULUS10584",
     "Replaces English voice acting with original Japanese audio. Requires xdelta3 and 7z/bsdtar.", False),
    ("is-hd", "HD interface", "ULUS10584|ULES01557",
     "Installs Karasu's GameBanana HD UI texture pack. Adds the French add-on when French is checked.", False),
    ("portraits", "Upscaled portraits", "ULUS10584",
     "Installs HD UI Portrait Edits over HD interface (enables HD interface automatically). Requires 7z/bsdtar.", False),
    ("is-prompts", "Xbox button prompts", "ULUS10584",
     "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in F1 to display them).", False),
    ("ep-hd", "PPSSPP HD textures", "p2ep",
     "Installs the community UI Upscale v0.50 pack for Eternal Punishment. Requires pycryptodome.", False),
    ("ep-prompts", "Xbox button prompts", "p2ep",
     "Replaces PSP button icons with Xbox glyphs (select PSP Original prompt style in F1 to display them).", False),
    ("ep-opening", "Restored opening", "p2ep",
     "Installs the HD opening movie patch for Eternal Punishment.", False),
    ("autosave", "Auto-Save & Quick-Resume", "p2is|p2ep",
     "Enables periodic auto-saves, quick-save (F5) and quick-load (F9).", False),
    ("theatre", "Climax Theatre (Windows only)", "ULUS10584|ULES01557",
     "Requires the Windows upstream patcher. Supply an already-patched ISO to play on Linux.", True),
    ("english", "English translation (Windows only)", "NPJH50581",
     "Requires the Windows upstream patcher. Supply an already-patched ISO to play on Linux.", True),
]


def requirement_text(supported: str, windows_only: bool) -> str:
    if windows_only:
        return "Requires Windows patcher (or use a pre-patched ISO)"
    tags = supported.split("|")
    labels = {
        "ULUS10584": "USA Innocent Sin (ULUS-10584)",
        "ULES01557": "Europe Innocent Sin (ULES-01557)",
        "NPJH50581": "Japan Eternal Punishment (NPJH-50581)",
        "p2is": "Innocent Sin",
        "p2ep": "Eternal Punishment",
    }
    return "Requires: " + " or ".join(labels.get(tag, tag) for tag in tags)


def is_patch_compatible(supported: str, profile: str, disc: str, windows_only: bool) -> bool:
    if windows_only or not profile:
        return False
    tags = supported.split("|")
    return disc in tags or profile in tags


def identify(path: Path) -> tuple[str, str, str]:
    disc = builder.prep.iso_disc_id(path)
    profile, _ = builder.edition(disc, set())
    return profile, TITLES[profile], disc


def build_command(
    iso,
    saves,
    tool,
    work,
    patches=None,
    psx_bin="",
    py_script="",
    py_interp="",
    code_mods="",
):
    cmd = [sys.executable, "-u", str(HERE / "build_linux.py"), str(iso), "--work", str(work)]
    if saves:
        cmd.extend(["--saves", str(saves)])
    selected = sorted(set(patches or ()))
    if selected:
        cmd.extend(["--patches", ",".join(selected)])
    if "uncensored" in selected and psx_bin:
        cmd.extend(["--psx-bin", str(psx_bin)])
    if code_mods:
        cmd.extend(["--code-mods", str(code_mods)])
    if py_script:
        cmd.extend(["--python-decrypt-script", str(py_script)])
        if py_interp:
            cmd.extend(["--python-decrypt-interpreter", str(py_interp)])
        return cmd
    helper = tool or shutil.which("pspdecrypt") or HERE / "linux_pspdecrypt.py"
    return cmd + ["--pspdecrypt", str(helper)]


def video_test_env(base_env: dict[str, str], mode: str) -> dict[str, str]:
    env = dict(base_env)
    env.pop("P2_SW_GPU", None)
    env.pop("P2_VULKAN", None)
    env[mode] = "1"
    env["P2_SAFE_VIDEO"] = "1"
    env["P2_NO_CONFIG_SAVE"] = "1"
    env["P2_SHADER"] = "0"
    env["P2_XBRZ"] = "0"
    env["P2_AA"] = "0"
    env["P2_INTERNAL_SCALE"] = "1"
    return env


def distro_install_hint(missing: list[str]) -> str:
    if shutil.which("apt-get"):
        return (
            "Debian/Ubuntu: sudo apt install python3 python3-tk build-essential cmake ninja-build "
            "libavcodec-dev libavutil-dev glslang-tools xdelta3 p7zip-full python3-pycryptodome\n"
            "Optional (skip if unavailable — SDL3 3.4.16 builds automatically from source): libsdl3-dev\n"
            "Recommended for SDL3 source builds: libx11-dev libxext-dev libxrandr-dev libxcursor-dev "
            "libxi-dev libxfixes-dev libxss-dev libwayland-dev libxkbcommon-dev libasound2-dev libpulse-dev libvulkan-dev"
        )
    if shutil.which("dnf"):
        return (
            "Fedora: sudo dnf install python3 python3-tkinter gcc-c++ cmake ninja-build "
            "SDL3-devel ffmpeg-devel glslang xdelta p7zip python3-pycryptodomex"
        )
    if shutil.which("pacman"):
        return (
            "Arch: sudo pacman -S python tk base-devel cmake ninja sdl3 ffmpeg glslang "
            "xdelta3 7zip python-pycryptodome"
        )
    return "Missing: " + ", ".join(missing) + ". See LINUX_SETUP.md for package names."


def backup_saves_zip(exe_path: Path, destination: Path) -> int:
    psp_dir = exe_path.parent / "game/ms0/PSP"
    roots = [psp_dir / "SAVEDATA", psp_dir / "AUTOSAVE"]
    files: list[Path] = []
    for root in roots:
        if root.is_dir():
            files.extend(p for p in sorted(root.rglob("*")) if p.is_file() and not p.is_symlink())
    if not files:
        raise ValueError("No SAVEDATA or AUTOSAVE files were found for this game yet.")
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for item in files:
            zf.write(item, arcname=item.relative_to(psp_dir).as_posix())
    return len(files)


def restore_saves_zip(exe_path: Path, archive: Path, overwrite: bool = False) -> int:
    psp_dir = (exe_path.parent / "game/ms0/PSP").resolve()
    restored = 0
    with zipfile.ZipFile(archive, "r") as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            rel = Path(info.filename)
            if rel.is_absolute() or ".." in rel.parts or not rel.parts or rel.parts[0] not in {"SAVEDATA", "AUTOSAVE"}:
                continue
            dest = (psp_dir / rel).resolve()
            if psp_dir not in dest.parents:
                raise ValueError(f"Unsafe path in save backup: {info.filename}")
            if dest.exists() and not overwrite:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(info, "r") as src, dest.open("wb") as out:
                shutil.copyfileobj(src, out)
            restored += 1
    return restored


def migrate_saves(src_exe: Path, dst_exe: Path, overwrite: bool = False) -> int:
    src_psp = src_exe.parent / "game/ms0/PSP"
    dst_psp = dst_exe.parent / "game/ms0/PSP"
    copied = 0
    for sub in ("SAVEDATA", "AUTOSAVE"):
        root = src_psp / sub
        if not root.is_dir():
            continue
        for item in sorted(root.rglob("*")):
            if not item.is_file() or item.is_symlink():
                continue
            dest = dst_psp / item.relative_to(src_psp)
            if dest.exists() and not overwrite:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(item, dest)
            copied += 1
    return copied


def create_desktop_shortcut(label: str, exe_path: Path, desktop_dir: Path | None = None) -> Path:
    target_dir = desktop_dir or (Path.home() / "Desktop")
    target_dir.mkdir(parents=True, exist_ok=True)
    slug = re.sub(r"[^A-Za-z0-9._-]+", "-", label).strip("-") or exe_path.name
    shortcut = target_dir / f"persona2-{slug}.desktop"
    content = (
        "[Desktop Entry]\n"
        "Type=Application\n"
        f"Name=Persona 2 — {label}\n"
        f'Exec="{exe_path}"\n'
        f"Path={exe_path.parent}\n"
        "Categories=Game;\n"
        "Terminal=false\n"
    )
    shortcut.write_bytes(content.encode("utf-8"))
    shortcut.chmod(0o755)
    return shortcut


def parse_latest_linux_release(payload: str) -> tuple[tuple[int, ...], str] | None:
    try:
        items = json.loads(payload)
    except (ValueError, TypeError):
        return None
    if not isinstance(items, list):
        return None
    best: tuple[tuple[int, ...], str] | None = None
    for entry in items:
        if not isinstance(entry, dict):
            continue
        tag = str(entry.get("tag_name", ""))
        m = re.match(r"^linux-v(\d+)\.(\d+)(?:\.(\d+))?$", tag)
        if not m:
            continue
        ver = tuple(int(p or 0) for p in m.groups())
        url = str(entry.get("html_url", "https://github.com/Saumayd/Persona2-PSP-Recomp/releases"))
        if best is None or ver > best[0]:
            best = (ver, url)
    return best


def is_newer_version(current: tuple[int, ...], candidate: tuple[int, ...]) -> bool:
    return candidate > current


def available(work: Path) -> dict[str, Path]:
    result = {}
    for profile, title in TITLES.items():
        for folder in sorted(work.glob(profile + "-????????????????")):
            exe = folder / "build/bin" / profile
            if exe.is_file() and os.access(exe, os.X_OK) and (folder / ".ready").is_file():
                result[f"{title}   ·   {folder.name[-8:]}"] = exe
    return result


def completed_path(work: Path, value: str) -> Path:
    path = Path(value)
    if (path.name not in TITLES or path.parent.name != "bin" or path.parents[1].name != "build"
            or path.parents[3] != work or not path.parents[2].name.startswith(path.name + "-")
            or not path.is_file() or not os.access(path, os.X_OK)):
        raise ValueError("Build finished without a working game executable.")
    return path


class App:
    def __init__(self, root, work=WORK):
        self.root, self.work = root, work
        self.proc = None
        self.events = queue.Queue()
        self.path = {}
        self.locked = []
        self.patch_rows = {}
        self.profile = ""
        self.disc = ""
        self.psx_bin = ""
        self.code_mods_dir = ""
        self.py_script = ""
        self.py_interp = ""
        self.log = None
        self.closing = False
        self.cancelled = False
        self.lines = []

        root.title("Persona 2  •  Linux Recompiler v1.2.2")
        root.configure(bg=BG)
        root.minsize(760, 720)
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.option_add("*Font", "Helvetica 10")

        main = tk.Frame(root, bg=BG, padx=22, pady=14)
        main.pack(fill="both", expand=True)
        self.label(main, "PERSONA  2     /     LINUX     •     v1.2.2", "#ff809d", 10, True)
        self.label(main, "Build your game", INK, 22, True)
        self.label(main, "Windows feature parity: FSR 1.0 + 6 AA modes, HD textures, French v1.2.1, Auto-Save & auto SDL3 fallback.").pack_configure(pady=(0, 8))

        card = tk.Frame(main, bg=PANEL, padx=14, pady=8)
        card.pack(fill="x")
        self.row(card, "iso", "PSP game ISO", "Choose ISO")
        self.detected = self.label(card, "Select a .iso file to identify the game.", DIM, 10)
        self.row(card, "saves", "PSP saves", "Add folder")
        self.row(card, "tool", "PSPDecrypt", "Choose tool")

        dec_row = tk.Frame(card, bg=PANEL)
        dec_row.pack(fill="x", pady=(4, 0))
        self.dec_btn = self.button(dec_row, "Decryptor: Auto PSPDecrypt (default)", self.choose_python_decrypt)
        self.dec_btn.pack(side="left")
        self.locked.append(self.dec_btn)
        self.dec_clear = self.button(dec_row, "Use default", self.clear_python_decrypt)
        self.dec_clear.pack(side="left", padx=(6, 0))
        self.locked.append(self.dec_clear)
        tk.Label(
            dec_row,
            text="Saves and tool are optional.",
            bg=PANEL, fg=DIM, font=("Helvetica", 9),
        ).pack(side="right")

        self.label(main, "Optional patches", INK, 12, True).pack_configure(pady=(10, 0))
        self.patch_hint = self.label(
            main, "Select a PSP ISO to enable compatible patches. Incompatible options stay visible below.", DIM, 9
        )
        self._build_patch_list(main)

        buttons = tk.Frame(main, bg=BG)
        buttons.pack(fill="x", pady=(10, 4))
        self.start = self.button(buttons, "Build game", self.build, RED)
        self.start.pack(side="left")
        self.start.config(state="disabled")
        self.locked.append(self.start)
        self.stop = self.button(buttons, "Cancel", self.cancel)
        self.stop.pack(side="left", padx=6)
        self.stop.config(state="disabled")
        self.button(buttons, "Build log", self.show_log).pack(side="right")

        self.bar = ttk.Progressbar(main, maximum=100)
        self.bar.pack(fill="x", pady=4)
        self.status = self.label(main, "The first build can take a while. You can leave this window open.")
        self.status.configure(wraplength=700, justify="left")
        self.update_url = ""
        self.status.bind("<Button-1>", lambda _e: webbrowser.open(self.update_url) if self.update_url else None)

        self.label(main, "Your games", INK, 14, True).pack_configure(pady=(10, 4))
        row = tk.Frame(main, bg=BG)
        row.pack(fill="x")
        self.library = ttk.Combobox(row, state="readonly", width=22)
        self.library.pack(side="left", fill="x", expand=True, padx=(0, 8))
        self.vtest_vk = self.button(row, "Test Vulkan", lambda: self.launch("P2_VULKAN"))
        self.vtest_vk.pack(side="left")
        self.vtest_sw = self.button(row, "Test SW", lambda: self.launch("P2_SW_GPU"))
        self.vtest_sw.pack(side="left", padx=(6, 0))
        self.backup_btn = self.button(row, "Saves ▾", self.show_saves_menu)
        self.backup_btn.pack(side="left", padx=(6, 0))
        self.shortcut_btn = self.button(row, "Tools ▾", self.show_tools_menu)
        self.shortcut_btn.pack(side="left", padx=(6, 0))
        self.open = self.button(row, "Open folder", self.folder)
        self.open.pack(side="left", padx=(6, 0))
        self.play = self.button(row, "Play", self.launch, RED)
        self.play.pack(side="left", padx=(6, 0))

        self.refresh_patches()
        self.refresh()
        root.after(120, self.poll)
        if not os.environ.get("P2_NO_UPDATE_CHECK"):
            threading.Thread(target=self._check_updates, daemon=True).start()

    def _build_patch_list(self, parent):
        outer = tk.Frame(parent, bg=PANEL, bd=0, highlightthickness=0)
        outer.pack(fill="both", expand=True, pady=(4, 0))
        canvas = tk.Canvas(outer, bg=PANEL, height=205, highlightthickness=0, bd=0)
        scrollbar = ttk.Scrollbar(outer, orient="vertical", command=canvas.yview)
        inner = tk.Frame(canvas, bg=PANEL)
        inner.bind("<Configure>", lambda _e: canvas.configure(scrollregion=canvas.bbox("all")))
        win_id = canvas.create_window((0, 0), window=inner, anchor="nw")
        canvas.bind("<Configure>", lambda e: canvas.itemconfigure(win_id, width=e.width))
        canvas.configure(yscrollcommand=scrollbar.set)
        canvas.pack(side="left", fill="both", expand=True, padx=4, pady=4)
        scrollbar.pack(side="right", fill="y")

        for key, title, supported, desc, win_only in PATCH_CATALOG:
            card = tk.Frame(inner, bg=CARD_OFF, padx=8, pady=5)
            card.pack(fill="x", padx=4, pady=2)
            var = tk.BooleanVar(value=False)
            top = tk.Frame(card, bg=CARD_OFF)
            top.pack(fill="x")
            check = tk.Checkbutton(
                top, variable=var, bg=CARD_OFF, activebackground=CARD_OFF,
                selectcolor=BG, highlightthickness=0, bd=0,
                command=lambda k=key: self._on_patch_toggle(k),
            )
            check.pack(side="left")
            lbl_title = tk.Label(top, text=title, bg=CARD_OFF, fg=INK, font=("Helvetica", 10, "bold"), anchor="w")
            lbl_title.pack(side="left", padx=(4, 0))
            lbl_desc = tk.Label(
                card, text=desc, bg=CARD_OFF, fg=DIM, font=("Helvetica", 9),
                anchor="w", justify="left", wraplength=660,
            )
            lbl_desc.pack(fill="x", padx=(24, 0))
            self.patch_rows[key] = {
                "var": var, "check": check, "card": card, "top": top,
                "title": lbl_title, "detail": lbl_desc,
                "supported": supported, "desc": desc, "windows_only": win_only,
            }

    def _on_patch_toggle(self, key: str):
        info = self.patch_rows[key]
        if key == "uncensored":
            if info["var"].get():
                chosen = filedialog.askopenfilename(
                    title="Choose the original Japanese Innocent Sin PS1 BIN (SLPS-02100)",
                    filetypes=[("PS1 raw disc image", "*.bin *.BIN"), ("All files", "*")],
                )
                if chosen:
                    self.psx_bin = chosen
                else:
                    info["var"].set(False)
                    self.psx_bin = ""
            else:
                self.psx_bin = ""
        elif key == "portraits" and info["var"].get():
            hd = self.patch_rows.get("is-hd")
            if hd and is_patch_compatible(hd["supported"], self.profile, self.disc, hd["windows_only"]):
                hd["var"].set(True)

    def selected_patches(self) -> list[str]:
        result = []
        for key, info in self.patch_rows.items():
            if info["var"].get() and is_patch_compatible(
                info["supported"], self.profile, self.disc, info["windows_only"]
            ):
                result.append(key)
        return result

    def refresh_patches(self):
        busy = self.proc is not None
        if not self.profile:
            self.patch_hint.config(text="Select a PSP ISO to enable compatible patches. Incompatible options stay visible below.")
        else:
            game_name = TITLES.get(self.profile, self.profile)
            self.patch_hint.config(text=f"Showing all patches for {game_name} ({self.disc}). Greyed-out options require a different edition or Windows.")
        for key, info in self.patch_rows.items():
            compat = is_patch_compatible(info["supported"], self.profile, self.disc, info["windows_only"])
            if not compat:
                info["var"].set(False)
                if key == "uncensored":
                    self.psx_bin = ""
            bg = CARD_ON if compat else CARD_OFF
            info["card"].config(bg=bg)
            info["top"].config(bg=bg)
            info["check"].config(bg=bg, activebackground=bg, state="normal" if (compat and not busy) else "disabled")
            info["title"].config(bg=bg, fg=INK if compat else MUTED)
            note = info["desc"] if compat else f"{info['desc']} ({requirement_text(info['supported'], info['windows_only'])})"
            info["detail"].config(bg=bg, fg=DIM if compat else MUTED, text=note)

    @staticmethod
    def label(parent, text, color=DIM, size=10, bold=False):
        item = tk.Label(parent, text=text, bg=parent["bg"], fg=color,
                        font=("Helvetica", size, "bold" if bold else "normal"))
        item.pack(anchor="w")
        return item

    @staticmethod
    def button(parent, text, action, color="#383b4f"):
        return tk.Button(parent, text=text, command=action, bg=color, fg=INK, relief="flat",
                         activebackground="#535970", activeforeground=INK, disabledforeground="#9596a4",
                         padx=10, pady=5, cursor="hand2", highlightthickness=0)

    def row(self, parent, key, text, action):
        line = tk.Frame(parent, bg=PANEL)
        line.pack(fill="x", pady=3)
        tk.Label(line, text=text, width=13, bg=PANEL, fg=INK, anchor="w").pack(side="left")
        self.path[key] = tk.StringVar()
        entry = tk.Entry(line, textvariable=self.path[key], state="readonly", readonlybackground=BG,
                         fg=INK, relief="flat", highlightthickness=0)
        entry.pack(side="left", fill="x", expand=True, ipady=5)
        for caption, callback in [(action, lambda: self.choose(key)), ("Clear", lambda: self.select(key, ""))]:
            btn = self.button(line, caption, callback)
            btn.pack(side="left", padx=(6, 0))
            self.locked.append(btn)

    def choose_python_decrypt(self):
        script = filedialog.askopenfilename(
            title="Select trusted local Python decryptor (.py)",
            filetypes=[("Python script", "*.py"), ("All files", "*")],
        )
        if not script:
            return
        interp = filedialog.askopenfilename(
            title="Select Python interpreter (Cancel uses current python3)",
            filetypes=[("All files", "*")],
        )
        self.py_script = script
        self.py_interp = interp or sys.executable
        self.dec_btn.config(text=f"Decryptor: {Path(script).name}")

    def clear_python_decrypt(self):
        self.py_script = ""
        self.py_interp = ""
        self.dec_btn.config(text="Decryptor: Auto PSPDecrypt (default)")

    def choose(self, key):
        if key == "saves":
            path = filedialog.askdirectory(title="Choose SAVEDATA or your PSP memory stick backup")
        else:
            types = [("Disc images", "*.iso *.ISO"), ("All files", "*")] if key == "iso" else [("All files", "*")]
            path = filedialog.askopenfilename(title="Choose your ISO" if key == "iso" else "Choose PSPDecrypt",
                                              filetypes=types)
        if path:
            self.select(key, path)

    def select(self, key, path):
        self.path[key].set(path)
        if key != "iso":
            return
        self.start.config(state="disabled")
        self.bar["value"] = 0
        self.profile = ""
        self.disc = ""
        self.detected.config(text="Choose a PSP ISO to continue.", fg=DIM)
        if not path:
            self.refresh_patches()
            return
        try:
            profile, title, disc = identify(Path(path))
        except Exception as exc:
            self.detected.config(text="Can't read this ISO. " + str(exc)[:64], fg="#ff9eb4")
            self.refresh_patches()
            return
        self.profile = profile
        self.disc = disc
        self.detected.config(text=f"{title}   /   {disc}", fg="#88ebc1")
        self.status.config(text="Ready to build. Existing save slots will be kept.")
        self.start.config(state="normal")
        self.refresh_patches()
        self.patch_rows["autosave"]["var"].set(True)

    def refresh(self, selected=None):
        self.games = available(self.work)
        self.library["values"] = list(self.games)
        self.library.set(next((k for k, v in self.games.items() if v == selected),
                              next(iter(self.games), "Build a game to add it here")))
        for button in (self.play, self.open, self.backup_btn, self.vtest_vk, self.vtest_sw):
            button.config(state="normal" if self.games and not self.proc else "disabled")
        self.shortcut_btn.config(state="normal" if not self.proc else "disabled")

    def build(self):
        if self.proc or not self.path["iso"].get():
            return
        try:
            probe = self.work if self.work.exists() else Path.home()
            free = shutil.disk_usage(probe).free
            if free < MIN_RECOMMENDED_FREE_BYTES:
                if not messagebox.askyesno(
                    "Low disk space",
                    f"Only {free / 1073741824:.1f} GB free at {probe}.\n"
                    "Building a Persona 2 game typically needs ~10 GB.\n\nContinue anyway?",
                ):
                    return
        except OSError:
            pass
        missing = [x for x in ("cmake", "ninja", "glslangValidator", "c++") if not shutil.which(x)]
        selected = self.selected_patches()
        if ("french" in selected or "undub" in selected) and not shutil.which("xdelta3"):
            missing.append("xdelta3")
        if ("undub" in selected or "portraits" in selected) and not (
            shutil.which("7z") or shutil.which("7zz") or shutil.which("7za") or shutil.which("bsdtar")
        ):
            missing.append("p7zip-full (7z) or bsdtar")
        if missing:
            messagebox.showerror(
                "Missing tools",
                "Missing: " + ", ".join(missing) + "\n\n" + distro_install_hint(missing),
            )
            return
        if "uncensored" in selected and not self.psx_bin:
            messagebox.showerror("PS1 BIN required", "Select your Japanese Innocent Sin PS1 BIN (SLPS-02100) for Uncensored.")
            return
        args = build_command(
            self.path["iso"].get(),
            self.path["saves"].get(),
            self.path["tool"].get(),
            self.work,
            patches=selected,
            psx_bin=self.psx_bin,
            py_script=self.py_script,
            py_interp=self.py_interp,
            code_mods=self.code_mods_dir,
        )
        try:
            self.work.mkdir(parents=True, exist_ok=True)
            self.proc = subprocess.Popen(args, cwd=self.work, start_new_session=True, stdin=subprocess.DEVNULL,
                                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        except OSError as exc:
            messagebox.showerror("Could not start", str(exc))
            return
        self.cancelled = False
        self.lines = []
        if self.log and self.log.winfo_exists():
            self.console.delete("1.0", "end")
        self.result = ""
        self.error = ""
        for item in self.locked + [self.play, self.open, self.backup_btn, self.shortcut_btn, self.vtest_vk, self.vtest_sw]:
            item.config(state="disabled")
        self.stop.config(state="normal")
        self.refresh_patches()
        self.status.config(text="Checking your ISO and preparing game files…")
        self.bar["value"] = 5
        threading.Thread(target=self.read, args=(self.proc,), daemon=True).start()

    def read(self, proc):
        with proc.stdout:
            for line in proc.stdout:
                self.events.put(line.rstrip())
        self.events.put(proc.wait())

    def show_log(self):
        if self.log and self.log.winfo_exists():
            self.log.lift()
            return
        self.log = tk.Toplevel(self.root)
        self.log.title("Build log  •  Review personal paths before sharing")
        from tkinter.scrolledtext import ScrolledText
        self.console = ScrolledText(self.log, bg=BG, fg=INK, font="TkFixedFont", width=96, height=26)
        self.console.pack(fill="both", expand=True)
        self.console.insert("end", "\n".join(self.lines) + "\n")
        self.console.see("end")

    def poll(self):
        self.root.after(120, self.poll)
        for _ in range(150):
            try:
                line = self.events.get_nowait()
            except queue.Empty:
                break
            if isinstance(line, int):
                self.finish(line)
                break
            self.lines.append(line)
            if self.log and self.log.winfo_exists():
                self.console.insert("end", line + "\n")
                self.console.see("end")
            if line.startswith("##step|") and line.count("|") >= 2:
                _, amount, label = line.split("|", 2)
                if amount.isdigit():
                    self.bar["value"] = int(amount)
                    self.status.config(text=label)
            elif line.startswith("Ready: "):
                self.result = line[7:]
            elif line.startswith("[") and "] " in line:
                self.status.config(text="Compiling   " + line.split("] ", 1)[0] + "]")
            elif not self.error and ("error:" in line.lower() or "failed" in line.lower()):
                self.error = line

    def finish(self, code):
        self.proc = None
        self.stop.config(state="disabled")
        for item in self.locked:
            item.config(state="normal")
        exe = None
        try:
            if self.cancelled:
                self.status.config(text="Build cancelled. Choose Build game to retry.")
                return
            if code:
                raise ValueError(self.error or "See Build log for details.")
            exe = completed_path(self.work, self.result)
            (exe.parents[2] / ".ready").touch()
            self.bar["value"] = 100
            self.status.config(text="Startup check passed. Choose Play to launch your game.")
        except (IndexError, ValueError, OSError) as exc:
            self.status.config(text=f"Build failed (exit {code}). Open Build log for details.")
            messagebox.showerror("Build failed", str(exc)[:500])
        finally:
            self.refresh_patches()
            self.refresh(exe)
            if self.closing:
                self.root.destroy()

    def cancel(self):
        if self.proc and self.proc.poll() is None:
            self.cancelled = True
            self.stop.config(state="disabled")
            self.status.config(text="Stopping build…")
            try:
                os.killpg(self.proc.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass

    def close(self):
        if self.proc:
            if messagebox.askyesno("Build in progress", "Cancel this build before closing?"):
                self.closing = True
                self.cancel()
            return
        self.root.destroy()

    def _check_updates(self):
        try:
            req = urllib.request.Request(
                "https://api.github.com/repos/Saumayd/Persona2-PSP-Recomp/releases?per_page=10",
                headers={"Accept": "application/vnd.github+json", "User-Agent": "Persona2LinuxRecompiler/1.2.2"},
            )
            with urllib.request.urlopen(req, timeout=6) as resp:
                parsed = parse_latest_linux_release(resp.read(131072).decode("utf-8", errors="replace"))
            if parsed and is_newer_version(APP_VERSION, parsed[0]):
                ver_str = ".".join(str(p) for p in parsed[0])
                url = parsed[1]
                self.root.after(0, lambda: self._show_update_banner(ver_str, url))
        except Exception:
            pass

    def _show_update_banner(self, ver_str: str, url: str):
        if not self.root.winfo_exists():
            return
        self.update_url = url
        self.status.config(text=f"Update available: linux-v{ver_str} (click here to open GitHub Releases)", fg="#ffcf7a", cursor="hand2")

    def show_saves_menu(self):
        exe = self.games.get(self.library.get())
        if not exe:
            return
        menu = tk.Menu(self.root, tearoff=0)
        menu.add_command(label="Backup saves (ZIP)...", command=self.backup_saves)
        menu.add_command(label="Restore saves (ZIP)...", command=self.restore_saves)
        sub = tk.Menu(menu, tearoff=0)
        others = [(k, v) for k, v in self.games.items() if v != exe]
        if others:
            for lbl, src_exe in others:
                sub.add_command(label=lbl, command=lambda s=src_exe, d=exe: self._migrate_from(s, d))
            menu.add_cascade(label="Migrate from another build", menu=sub)
        else:
            menu.add_command(label="Migrate from another build", state="disabled")
        bx = self.backup_btn.winfo_rootx()
        by = self.backup_btn.winfo_rooty() + self.backup_btn.winfo_height()
        menu.tk_popup(bx, by)

    def restore_saves(self):
        exe = self.games.get(self.library.get())
        if not exe:
            return
        src = filedialog.askopenfilename(title="Choose a Persona 2 save backup ZIP", filetypes=[("ZIP archives", "*.zip")])
        if not src:
            return
        answer = messagebox.askyesnocancel(
            "Restore saves",
            "Overwrite existing save files if conflicts are found?\n\n"
            "Yes = Overwrite existing\nNo = Restore missing files only",
        )
        if answer is None:
            return
        try:
            count = restore_saves_zip(exe, Path(src), overwrite=bool(answer))
            self.status.config(text=f"Restored {count} save file(s) from {Path(src).name}.")
        except (OSError, ValueError, zipfile.BadZipFile) as exc:
            messagebox.showerror("Restore failed", str(exc))

    def _migrate_from(self, src_exe: Path, dst_exe: Path):
        answer = messagebox.askyesnocancel(
            "Migrate saves",
            "Overwrite existing save files in the selected build?\n\n"
            "Yes = Overwrite existing\nNo = Copy missing files only",
        )
        if answer is None:
            return
        try:
            count = migrate_saves(src_exe, dst_exe, overwrite=bool(answer))
            self.status.config(text=f"Migrated {count} save file(s).")
        except OSError as exc:
            messagebox.showerror("Migration failed", str(exc))

    def show_tools_menu(self):
        exe = self.games.get(self.library.get())
        menu = tk.Menu(self.root, tearoff=0)
        menu.add_command(label="Create desktop shortcut", command=self.make_shortcut, state="normal" if exe else "disabled")
        menu.add_separator()
        menu.add_command(label="Install HD texture pack (ZIP)...", command=lambda: self.install_hd_pack(False), state="normal" if exe else "disabled")
        menu.add_command(label="Install HD texture pack (folder)...", command=lambda: self.install_hd_pack(True), state="normal" if exe else "disabled")
        menu.add_separator()
        mod_lbl = (
            "Select code mods folder (build-time C++)..."
            if not self.code_mods_dir
            else f"Code mods: {Path(self.code_mods_dir).name} (change...)"
        )
        menu.add_command(label=mod_lbl, command=self.choose_code_mods)
        if self.code_mods_dir:
            menu.add_command(label="Clear code mods", command=self.clear_code_mods)
        menu.tk_popup(self.shortcut_btn.winfo_rootx(), self.shortcut_btn.winfo_rooty() + self.shortcut_btn.winfo_height())

    def choose_code_mods(self):
        if not messagebox.askyesno(
            "Trusted code mods",
            "Build-time code mods compile arbitrary C/C++ directly into your game executable.\n"
            "Only enable p2mod.json mods from authors whose code you trust.\n\nSelect a code mods folder?",
        ):
            return
        chosen = filedialog.askdirectory(title="Select CodeMods folder (or a single mod folder with p2mod.json)")
        if chosen:
            self.code_mods_dir = chosen
            self.status.config(text=f"Code mods selected: {Path(chosen).name} (applied on next Build game).")

    def clear_code_mods(self):
        self.code_mods_dir = ""
        self.status.config(text="Code mods cleared.")

    def install_hd_pack(self, is_folder: bool):
        exe = self.games.get(self.library.get())
        if not exe:
            return
        if is_folder:
            chosen = filedialog.askdirectory(title="Choose an extracted PPSSPP HD texture pack folder")
        else:
            chosen = filedialog.askopenfilename(title="Choose a PPSSPP HD texture pack ZIP", filetypes=[("ZIP archives", "*.zip")])
        if not chosen:
            return
        try:
            dest, count = p2_mods.install_manual_texture_pack(Path(chosen), exe.parent / "game")
            self.status.config(text=f"Installed {count} textures into {dest.name}.")
        except (OSError, ValueError, zipfile.BadZipFile) as exc:
            messagebox.showerror("HD texture pack", str(exc))

    def make_shortcut(self):
        label = self.library.get()
        exe = self.games.get(label)
        if not exe:
            return
        try:
            path = create_desktop_shortcut(label, exe)
            self.status.config(text=f"Created desktop shortcut: {path.name}")
        except OSError as exc:
            messagebox.showerror("Could not create shortcut", str(exc))

    def backup_saves(self):
        exe = self.games.get(self.library.get())
        if not exe:
            return
        stamp = time.strftime("%Y%m%d-%H%M%S")
        target = filedialog.asksaveasfilename(
            title="Save backup ZIP",
            defaultextension=".zip",
            initialfile=f"persona2-{exe.name}-saves-{stamp}.zip",
            filetypes=[("ZIP archives", "*.zip")],
        )
        if not target:
            return
        try:
            count = backup_saves_zip(exe, Path(target))
            self.status.config(text=f"Backed up {count} save file(s) to {Path(target).name}.")
        except (OSError, ValueError, zipfile.BadZipFile) as exc:
            messagebox.showerror("Backup failed", str(exc))

    def folder(self):
        try:
            subprocess.Popen(["xdg-open", str(self.games[self.library.get()].parent)])
        except OSError as exc:
            messagebox.showerror("Could not open folder", str(exc))

    def launch(self, test_mode: str | None = None):
        exe = self.games[self.library.get()]
        kwargs = {"cwd": exe.parent, "start_new_session": True}
        if test_mode:
            kwargs["env"] = video_test_env(os.environ, test_mode)
            self.status.config(text="Video test only. Close the game and use Play for your usual settings.")
        try:
            subprocess.Popen([str(exe)], **kwargs)
        except OSError as exc:
            messagebox.showerror("Could not launch game", str(exc))


if __name__ == "__main__":
    window = tk.Tk()
    App(window)
    window.mainloop()
