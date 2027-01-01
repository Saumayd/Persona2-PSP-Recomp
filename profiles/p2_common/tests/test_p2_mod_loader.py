import json
from pathlib import Path
import tempfile
import unittest

import p2_mod_loader as loader


def write_mod(root: Path, mod_id: str, *, profiles=("p2ep",), disc_ids=(), hooks=None, extra_src=True) -> Path:
    mod_dir = root / mod_id
    (mod_dir / "src").mkdir(parents=True)
    (mod_dir / "include").mkdir(parents=True)
    if extra_src:
        (mod_dir / "include/mod_hooks.hpp").write_text("void on_turn();\n", encoding="utf-8")
        (mod_dir / "src/mod_main.cpp").write_text('#include "mod_hooks.hpp"\nvoid on_turn() {}\n', encoding="utf-8")
    manifest = {
        "id": mod_id,
        "name": f"Mod {mod_id}",
        "version": "1.0.0",
        "profiles": list(profiles),
        "disc_ids": list(disc_ids),
        "sources": ["src/mod_main.cpp"] if extra_src else [],
        "include_dirs": ["include"],
        "defines": ["P2_TEST_MOD=1"],
        "hooks": hooks if hooks is not None else [
            {
                "file": "generated_unit_*.cpp",
                "anchor": "step_battle();",
                "mode": "after",
                "code": "\n    on_turn();",
                "include": "mod_hooks.hpp",
                "expected_matches": 1,
            }
        ],
    }
    (mod_dir / "p2mod.json").write_text(json.dumps(manifest), encoding="utf-8")
    return mod_dir


class CodeModLoaderTests(unittest.TestCase):
    def test_discover_filters_by_profile_and_disc(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write_mod(root, "ep-only", profiles=("p2ep",), disc_ids=("NPJH-50581",))
            write_mod(root, "is-only", profiles=("p2is",))
            found_ep = loader.discover_mods(root, "p2ep", "NPJH50581")
            self.assertEqual([m.mod_id for m in found_ep], ["ep-only"])
            self.assertEqual(loader.discover_mods(root, "p2ep", "ULJM06081"), [])
            self.assertEqual([m.mod_id for m in loader.discover_mods(root, "p2is", "ULUS10584")], ["is-only"])

    def test_stage_applies_hooks_without_mutating_vanilla_generated(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mods_root = root / "mods"
            write_mod(mods_root, "press-turn")
            vanilla = root / "generated"
            vanilla.mkdir()
            (vanilla / "inputs.txt").write_text("abc\n", encoding="ascii")
            (vanilla / "generated_registry.cpp").write_text("// reg\n", encoding="utf-8")
            unit = vanilla / "generated_unit_0001.cpp"
            unit.write_text("void fn() {\n    step_battle();\n}\n", encoding="utf-8")

            mods = loader.discover_mods(mods_root, "p2ep", "NPJH50581")
            staged = root / "generated-modded"
            out = loader.stage_modded_generated(vanilla, staged, mods)
            self.assertEqual(out, staged)
            self.assertNotIn("on_turn", unit.read_text(encoding="utf-8"))
            patched = (staged / "generated_unit_0001.cpp").read_text(encoding="utf-8")
            self.assertIn('#include "mod_hooks.hpp"', patched)
            self.assertIn("step_battle();\n    on_turn();", patched)
            manifest_cmake = (staged / "p2_mods_manifest.cmake").read_text(encoding="utf-8")
            self.assertIn("mod_main.cpp", manifest_cmake)
            self.assertIn("P2_TEST_MOD=1", manifest_cmake)

            # Re-running with identical inputs reuses staged directory cleanly.
            self.assertEqual(loader.stage_modded_generated(vanilla, staged, mods), staged)

    def test_expected_matches_and_path_traversal_fail_loudly(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mods_root = root / "mods"
            write_mod(
                mods_root,
                "bad-hook",
                hooks=[{"file": "generated_unit_*.cpp", "anchor": "missing();", "mode": "after", "code": "x();", "expected_matches": 1}],
            )
            vanilla = root / "generated"
            vanilla.mkdir()
            (vanilla / "generated_registry.cpp").write_text("", encoding="utf-8")
            (vanilla / "generated_unit_0001.cpp").write_text("void f() {}\n", encoding="utf-8")
            mods = loader.discover_mods(mods_root, "p2ep", "NPJH50581")
            with self.assertRaisesRegex(ValueError, "expected 1"):
                loader.stage_modded_generated(vanilla, root / "staged", mods)

            bad = root / "escape"
            bad.mkdir()
            (bad / "p2mod.json").write_text(
                json.dumps({"id": "escape", "profiles": ["p2ep"], "sources": ["../secret.cpp"]}),
                encoding="utf-8",
            )
            with self.assertRaisesRegex(ValueError, "Unsafe relative path"):
                loader.load_mod_manifest(bad)

    def test_regex_and_before_replace_modes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mods_root = root / "mods"
            write_mod(
                mods_root,
                "multi-mode",
                extra_src=False,
                hooks=[
                    {"file": "generated_unit_0002.cpp", "anchor": r"dmg = (\d+);", "mode": "replace", "code": "dmg = 999;", "regex": True, "expected_matches": 1},
                    {"file": "generated_unit_0002.cpp", "anchor": "end_turn();", "mode": "before", "code": "pre_end(); ", "expected_matches": 1},
                ],
            )
            vanilla = root / "generated"
            vanilla.mkdir()
            (vanilla / "generated_registry.cpp").write_text("", encoding="utf-8")
            (vanilla / "generated_unit_0002.cpp").write_text("dmg = 42;\nend_turn();\n", encoding="utf-8")
            mods = loader.discover_mods(mods_root, "p2ep", "NPJH50581")
            staged = loader.stage_modded_generated(vanilla, root / "staged", mods)
            result = (staged / "generated_unit_0002.cpp").read_text(encoding="utf-8")
            self.assertIn("dmg = 999;", result)
            self.assertIn("pre_end(); end_turn();", result)
