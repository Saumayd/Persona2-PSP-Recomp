#!/usr/bin/env python3
"""Fetch and compile a pinned PSPDecrypt revision on Linux on the first encrypted disc only."""

from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
import tempfile

REVISION = "c156627db7634d395c380c0a9589130f603307fc"
URL = "https://github.com/John-K/pspdecrypt.git"


def prepare(cache: Path) -> Path:
    directory = cache / REVISION
    binary = directory / "pspdecrypt"
    if not binary.is_file():
        print("##step|24|Getting PSPDecrypt from GitHub for this encrypted disc", flush=True)
        directory.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=directory) as tmp:
            root = Path(tmp)
            for args in (
                ["git", "init", "-q"],
                ["git", "fetch", "--depth=1", URL, REVISION],
                ["git", "checkout", "-q", "--detach", REVISION],
                ["make", "-j2", "CC=cc", "CXX=c++"],
            ):
                subprocess.run(args, cwd=root, check=True, timeout=300,
                               env=dict(os.environ, GIT_TERMINAL_PROMPT="0"))
            (root / "pspdecrypt").replace(binary)
    return binary


if __name__ == "__main__":
    try:
        exe = prepare(Path.home() / ".cache/Persona2Recompiler")
        os.execv(exe, [str(exe), *sys.argv[1:]])
    except (OSError, subprocess.SubprocessError) as exc:
        sys.exit(
            f"PSPDecrypt setup failed. Check GitHub access, Make, zlib and OpenSSL development files. {exc}"
        )
