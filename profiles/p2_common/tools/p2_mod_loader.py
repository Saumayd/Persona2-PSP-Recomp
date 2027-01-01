#!/usr/bin/env python3
"""Opt-in build-time C++ code mod loader for Persona 2 PSP Recomp."""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import tempfile

MANIFEST_NAME = "p2mod.json"
MOD_ID_RE = re.compile(r"^[a-z0-9][a-z0-9._-]{0,63}$")
HOOK_MODES = {"before", "after", "replace"}
DEFINE_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*(=[^\s;\"']*)?$")


@dataclass(frozen=True)
class CodeModHook:
    file_glob: str
    anchor: str
    mode: str
    code: str
    include: str | None = None
    regex: bool = False
    expected_matches: int | None = None


@dataclass(frozen=True)
class CodeMod:
    mod_id: str
    name: str
    version: str
    author: str
    description: str
    root: Path
    profiles: tuple[str, ...]
    disc_ids: tuple[str, ...]
    sources: tuple[str, ...]
    include_dirs: tuple[str, ...]
    defines: tuple[str, ...]
    hooks: tuple[CodeModHook, ...]


def _safe_rel_path(raw: str, mod_root: Path, *, must_exist: bool = True) -> Path:
    if not isinstance(raw, str) or not raw.strip():
        raise ValueError("Mod manifest path must be a non-empty string.")
    norm = raw.replace("\\", "/")
    rel = PurePosixPath(norm)
    if rel.is_absolute() or ".." in rel.parts or ":" in norm:
        raise ValueError(f"Unsafe relative path in mod manifest: {raw}")
    root_resolved = mod_root.resolve()
    full = (root_resolved / Path(*rel.parts)).resolve()
    if full != root_resolved and root_resolved not in full.parents:
        raise ValueError(f"Mod path escapes mod folder: {raw}")
    if must_exist and not full.exists():
        raise ValueError(f"Mod path does not exist: {raw} (in {mod_root.name})")
    return full


def load_mod_manifest(mod_dir: Path) -> CodeMod:
    manifest_path = mod_dir / MANIFEST_NAME
    if not manifest_path.is_file():
        raise ValueError(f"Missing {MANIFEST_NAME} in {mod_dir}")
    data = json.loads(manifest_path.read_text(encoding="utf-8-sig"))
    if not isinstance(data, dict):
        raise ValueError(f"{manifest_path}: manifest must be a JSON object.")

    mod_id = str(data.get("id", "")).strip()
    if not MOD_ID_RE.match(mod_id):
        raise ValueError(f"{manifest_path}: invalid mod id {mod_id!r} (use lowercase a-z, 0-9, ., _, -).")
    name = str(data.get("name", mod_id)).strip() or mod_id
    version = str(data.get("version", "0.0.0")).strip()
    author = str(data.get("author", "")).strip()
    description = str(data.get("description", "")).strip()

    profiles = tuple(str(p).strip().lower() for p in data.get("profiles", []) if str(p).strip())
    if not profiles or any(p not in {"p2is", "p2ep"} for p in profiles):
        raise ValueError(f"{manifest_path}: 'profiles' must contain 'p2is' and/or 'p2ep'.")
    disc_ids = tuple(str(d).replace("-", "").upper().strip() for d in data.get("disc_ids", []) if str(d).strip())

    sources = tuple(str(s).replace("\\", "/") for s in data.get("sources", []))
    for src in sources:
        p = _safe_rel_path(src, mod_dir, must_exist=True)
        if not p.is_file() or p.suffix.lower() not in {".cpp", ".cc", ".cxx", ".c"}:
            raise ValueError(f"{manifest_path}: unsupported source file {src!r}")

    include_dirs = tuple(str(d).replace("\\", "/") for d in data.get("include_dirs", []))
    for inc in include_dirs:
        p = _safe_rel_path(inc, mod_dir, must_exist=True)
        if not p.is_dir():
            raise ValueError(f"{manifest_path}: include_dirs entry is not a directory: {inc!r}")

    defines = tuple(str(d).strip() for d in data.get("defines", []) if str(d).strip())
    for d in defines:
        if not DEFINE_RE.match(d):
            raise ValueError(f"{manifest_path}: invalid preprocessor define {d!r}")

    hooks: list[CodeModHook] = []
    raw_hooks = data.get("hooks", [])
    if not isinstance(raw_hooks, list):
        raise ValueError(f"{manifest_path}: 'hooks' must be a list.")
    for idx, item in enumerate(raw_hooks):
        if not isinstance(item, dict):
            raise ValueError(f"{manifest_path}: hook #{idx} must be an object.")
        file_glob = str(item.get("file", "generated_unit_*.cpp")).strip()
        if not file_glob or "/" in file_glob or "\\" in file_glob or ".." in file_glob:
            raise ValueError(f"{manifest_path}: hook #{idx} 'file' must be a generated filename or glob.")
        anchor = item.get("anchor")
        code = item.get("code")
        mode = str(item.get("mode", "after")).strip().lower()
        if not isinstance(anchor, str) or not anchor:
            raise ValueError(f"{manifest_path}: hook #{idx} requires a non-empty 'anchor'.")
        if not isinstance(code, str):
            raise ValueError(f"{manifest_path}: hook #{idx} requires a string 'code'.")
        if mode not in HOOK_MODES:
            raise ValueError(f"{manifest_path}: hook #{idx} invalid mode {mode!r} (use before/after/replace).")
        inc = item.get("include")
        if inc is not None:
            inc = str(inc).strip()
            if not inc or ".." in inc or "\n" in inc or '"' in inc:
                raise ValueError(f"{manifest_path}: hook #{idx} invalid include header {inc!r}.")
        is_regex = bool(item.get("regex", False))
        if is_regex:
            re.compile(anchor)
        expected = item.get("expected_matches")
        if expected is not None:
            if not isinstance(expected, int) or expected < 0:
                raise ValueError(f"{manifest_path}: hook #{idx} expected_matches must be a non-negative integer.")
        hooks.append(CodeModHook(
            file_glob=file_glob,
            anchor=anchor,
            mode=mode,
            code=code,
            include=inc,
            regex=is_regex,
            expected_matches=expected,
        ))

    return CodeMod(
        mod_id=mod_id,
        name=name,
        version=version,
        author=author,
        description=description,
        root=mod_dir.resolve(),
        profiles=profiles,
        disc_ids=disc_ids,
        sources=sources,
        include_dirs=include_dirs,
        defines=defines,
        hooks=tuple(hooks),
    )


def discover_mods(mods_root: Path, profile: str, disc_id: str) -> list[CodeMod]:
    root = mods_root.resolve()
    if not root.exists():
        raise ValueError(f"Code mods path does not exist: {root}")
    if not root.is_dir():
        raise ValueError(f"Code mods path must be a folder: {root}")

    candidates = [root] if (root / MANIFEST_NAME).is_file() else sorted(
        p for p in root.iterdir() if p.is_dir() and (p / MANIFEST_NAME).is_file()
    )
    norm_disc = disc_id.replace("-", "").upper()
    selected: list[CodeMod] = []
    seen_ids: set[str] = set()
    for folder in candidates:
        mod = load_mod_manifest(folder)
        if profile.lower() not in mod.profiles:
            continue
        if mod.disc_ids and norm_disc not in mod.disc_ids:
            continue
        if mod.mod_id in seen_ids:
            raise ValueError(f"Duplicate code mod id {mod.mod_id!r} in {root}")
        seen_ids.add(mod.mod_id)
        selected.append(mod)
    return selected


def compute_mods_digest(mods: list[CodeMod]) -> str:
    h = hashlib.sha256()
    for mod in sorted(mods, key=lambda m: m.mod_id):
        h.update(f"MOD:{mod.mod_id}:{mod.version}\n".encode("utf-8"))
        manifest = mod.root / MANIFEST_NAME
        h.update(manifest.read_bytes())
        files: set[Path] = set()
        for src in mod.sources:
            files.add(_safe_rel_path(src, mod.root))
        for inc in mod.include_dirs:
            inc_dir = _safe_rel_path(inc, mod.root)
            for item in sorted(inc_dir.rglob("*")):
                if item.is_file() and not item.is_symlink():
                    files.add(item.resolve())
        for item in sorted(files):
            rel = item.relative_to(mod.root).as_posix()
            h.update(f"FILE:{rel}\n".encode("utf-8"))
            h.update(item.read_bytes())
    return h.hexdigest()


def _apply_hook_to_text(text: str, hook: CodeModHook) -> tuple[str, int]:
    if hook.regex:
        pattern = re.compile(hook.anchor)
        def repl(match: re.Match[str]) -> str:
            matched = match.group(0)
            if hook.mode == "before":
                return hook.code + matched
            if hook.mode == "after":
                return matched + hook.code
            return hook.code
        return pattern.subn(repl, text)

    count = text.count(hook.anchor)
    if count == 0:
        return text, 0
    if hook.mode == "before":
        replacement = hook.code + hook.anchor
    elif hook.mode == "after":
        replacement = hook.anchor + hook.code
    else:
        replacement = hook.code
    return text.replace(hook.anchor, replacement), count


def _prepend_includes(text: str, includes: list[str]) -> str:
    missing = []
    for header in includes:
        directive = f'#include "{header}"'
        if directive not in text and header not in missing:
            missing.append(directive)
    if not missing:
        return text
    return "\n".join(missing) + "\n" + text


def _cmake_quote(path: Path) -> str:
    return '"' + path.resolve().as_posix().replace('"', '\\"') + '"'


def stage_modded_generated(vanilla_generated: Path, target_generated: Path, mods: list[CodeMod]) -> Path:
    vanilla = vanilla_generated.resolve(strict=True)
    if not mods:
        return vanilla

    digest = compute_mods_digest(mods)
    stamp_file = target_generated / ".mods-stamp"
    token = (vanilla / "inputs.txt").read_text(encoding="ascii") if (vanilla / "inputs.txt").is_file() else ""
    expected_stamp = f"{digest}\n{token}"
    if (
        (target_generated / "generated_registry.cpp").is_file()
        and (target_generated / "p2_mods_manifest.cmake").is_file()
        and stamp_file.is_file()
        and stamp_file.read_text(encoding="utf-8") == expected_stamp
    ):
        return target_generated

    target_generated.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".modstage-", dir=target_generated.parent) as tmp:
        stage = Path(tmp) / "generated_modded"
        shutil.copytree(vanilla, stage)

        mod_sources: list[Path] = []
        mod_includes: list[Path] = []
        mod_defines: list[str] = []

        mods_out_root = stage / "_mods"
        mods_out_root.mkdir(exist_ok=True)

        for mod in mods:
            dest_mod = mods_out_root / mod.mod_id
            dest_mod.mkdir(parents=True, exist_ok=True)
            for src in mod.sources:
                src_path = _safe_rel_path(src, mod.root)
                dst_path = dest_mod / src_path.relative_to(mod.root)
                dst_path.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src_path, dst_path)
                mod_sources.append(dst_path)
            for inc in mod.include_dirs:
                inc_dir = _safe_rel_path(inc, mod.root)
                dst_inc = dest_mod / inc_dir.relative_to(mod.root)
                shutil.copytree(inc_dir, dst_inc, dirs_exist_ok=True)
                mod_includes.append(dst_inc)
            mod_defines.extend(mod.defines)

            for hook in mod.hooks:
                matched_files = sorted(p for p in stage.glob(hook.file_glob) if p.is_file())
                total_matches = 0
                for cpp in matched_files:
                    original = cpp.read_text(encoding="utf-8")
                    patched, count = _apply_hook_to_text(original, hook)
                    if count > 0:
                        if hook.include:
                            patched = _prepend_includes(patched, [hook.include])
                        cpp.write_text(patched, encoding="utf-8")
                        total_matches += count
                if hook.expected_matches is not None and total_matches != hook.expected_matches:
                    raise ValueError(
                        f"Mod '{mod.mod_id}' hook on {hook.file_glob} ({hook.anchor[:48]!r}) "
                        f"matched {total_matches} time(s), expected {hook.expected_matches}."
                    )
                if total_matches == 0 and hook.expected_matches is None:
                    raise ValueError(
                        f"Mod '{mod.mod_id}' hook on {hook.file_glob} ({hook.anchor[:48]!r}) matched 0 times."
                    )

        # Rewrite paths relative to final target_generated directory.
        def relocate(p: Path) -> Path:
            return target_generated / p.relative_to(stage)

        cmake_lines = [
            "# Generated automatically by p2_mod_loader.py",
            "set(P2_CODE_MOD_SOURCES",
            *[f"    {_cmake_quote(relocate(p))}" for p in mod_sources],
            ")",
            "set(P2_CODE_MOD_INCLUDE_DIRS",
            *[f"    {_cmake_quote(relocate(p))}" for p in mod_includes],
            ")",
            "set(P2_CODE_MOD_DEFINES",
            *[f'    "{d}"' for d in mod_defines],
            ")",
            "",
        ]
        (stage / "p2_mods_manifest.cmake").write_text("\n".join(cmake_lines), encoding="utf-8")
        (stage / ".mods-stamp").write_text(expected_stamp, encoding="utf-8")

        if target_generated.exists():
            shutil.rmtree(target_generated)
        stage.rename(target_generated)

    return target_generated
