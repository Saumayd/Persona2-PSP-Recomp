import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from test_prepare_p2_iso import make_iso
import build_linux


class LinuxBuildTests(unittest.TestCase):
    def test_build_pipeline_reuses_prepared_game_and_generated_code(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for profile, disc in (("p2is", "ULUS-10584"), ("p2ep", "ULJM-06081")):
                with self.subTest(profile=profile):
                    dump = root / f"{profile}.iso"
                    make_iso(dump, disc, b"synthetic")
                    self.assertEqual(build_linux.edition(build_linux.prep.iso_disc_id(dump), set()),
                                     (profile, set()))
                    install = root / profile
                    tool = install / "compiler/psp_recomp"
                    tool.parent.mkdir(parents=True)
                    tool.write_bytes(b"compiler fixture")
                    args = SimpleNamespace(pspdecrypt=None, saves=None, jobs=2)
                    expected = install / "build/bin" / profile
                    commands = []

                    def record(command, **kwargs):
                        commands.append((command, kwargs))
                        if command[0] == tool:
                            (command[-1] / "generated_registry.cpp").touch()

                    with patch.object(build_linux, "run", side_effect=record):
                        self.assertEqual(build_linux.build_install(args, dump, profile, install), expected)
                        self.assertEqual(build_linux.build_install(args, dump, profile, install), expected)

                    self.assertEqual(sum(command[0] == tool for command, _ in commands), 1)
                    self.assertIn(([expected, "--smoke"], {"cwd": expected.parent, "timeout": 60}), commands)
                    self.assertTrue(any(f"-DPSPRECOMP_PROFILE={profile}" in command for command, _ in commands))
                    self.assertEqual((expected.parent / "game/disc.iso").read_bytes(), dump.read_bytes())
                    self.assertTrue((expected.parent / "game/EBOOT.ELF").is_file())
                    self.assertTrue((expected.parent / "configs/nids.csv").is_file())
                    cfg = (expected.parent / "p2_config.ini").read_text(encoding="ascii")
                    self.assertIn("gpu_backend=2", cfg)
                    self.assertIn("hd_textures=1", cfg)
                    self.assertIn("aa_mode=4", cfg)
                    self.assertIn("texture_filter=4", cfg)

    def test_patch_resolution_parity_and_windows_only_guard(self):
        self.assertEqual(
            build_linux.resolve_options("ULES01557", "french,is-hd,autosave"),
            ("p2is", {"french", "is-hd", "autosave"}),
        )
        self.assertEqual(
            build_linux.resolve_options("ULUS10584", "portraits,uncensored"),
            ("p2is", {"portraits", "is-hd", "uncensored"}),
        )
        self.assertEqual(
            build_linux.resolve_options("ULJM06081", "ep-hd,ep-prompts,ep-opening,autosave"),
            ("p2ep", {"ep-hd", "ep-prompts", "ep-opening", "autosave"}),
        )
        for disc, patch_name in (("ULUS10584", "theatre"), ("NPJH50581", "english")):
            with self.assertRaisesRegex(ValueError, "Windows upstream patcher"):
                build_linux.resolve_options(disc, patch_name)

    def test_install_id_separates_patches_and_python_decryptor(self):
        with tempfile.TemporaryDirectory() as temporary:
            script = Path(temporary) / "dec.py"
            script.write_text("# decrypt fixture\n", encoding="utf-8")
            base = build_linux.compute_install_id("a" * 64, set(), None)
            with_hd = build_linux.compute_install_id("a" * 64, {"is-hd"}, None)
            with_fr = build_linux.compute_install_id("a" * 64, {"french", "is-hd"}, None)
            with_py = build_linux.compute_install_id("a" * 64, {"is-hd"}, script)
            self.assertEqual(len({base, with_hd, with_fr, with_py}), 4)

    def test_check_patch_tools_reports_missing_dependencies(self):
        with patch.object(build_linux.shutil, "which", return_value=None):
            with self.assertRaisesRegex(ValueError, "xdelta3"):
                build_linux.check_patch_tools({"french"}, None, None)
            with self.assertRaisesRegex(ValueError, "7z"):
                build_linux.check_patch_tools({"portraits"}, None, None)
            with self.assertRaisesRegex(ValueError, "SLPS-02100"):
                build_linux.check_patch_tools({"uncensored"}, None, None)
