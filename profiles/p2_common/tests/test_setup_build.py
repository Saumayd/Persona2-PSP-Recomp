import struct
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import setup_build as setup  # noqa: E402


class SetupBuildTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.home = Path(temporary.name)

    def test_reconfigure_after_moving_setup_preserves_game(self):
        save = self.home / "bin/game/ms0/slot"
        save.parent.mkdir(parents=True)
        save.write_bytes(b"saved")
        cache = self.home / "CMakeCache.txt"
        for root, refresh in [(setup.SOURCE, False), (self.home / "earlier version", True)]:
            cache.write_text(f"CMAKE_HOME_DIRECTORY:INTERNAL={root}\n", encoding="utf8")
            with patch.object(setup, "run") as run:
                setup.configure_build("cmake", self.home, ["-G", "Ninja"], {})
                self.assertEqual("--fresh" in run.call_args.args[0], refresh)
            self.assertEqual(save.read_bytes(), b"saved")

    def test_tool_paths_require_the_expected_executable_name(self):
        trusted = self.home / "cmake.exe"
        trusted.touch()
        self.assertEqual(setup.validate_executable(trusted, {"cmake.exe"}, "compiler"), trusted.resolve())
        with self.assertRaisesRegex(ValueError, "must point to"):
            setup.validate_executable(trusted, {"ninja.exe"}, "build tool")

    def test_disc_and_patch_compatibility(self):
        options = {"uncensored", "autosave", "theatre", "undub"}
        self.assertEqual(setup.edition("ULUS10584", options), ("p2is", options))
        for disc in ("ULES01557", "NPJH50581", "ULJM06081"):
            with self.assertRaises(ValueError):
                setup.edition(disc, {"uncensored"})
        self.assertEqual(setup.edition("ULUS10584", {"portraits", "theatre"}),
                         ("p2is", {"portraits", "is-hd", "theatre"}))
        self.assertEqual(setup.edition("ULES01557", {"theatre", "autosave"}), ("p2is", {"theatre", "autosave"}))
        self.assertEqual(setup.edition("ULES01557", {"is-hd", "french"}), ("p2is", {"is-hd", "french"}))
        self.assertEqual(setup.edition("NPJH50581", {"english", "ep-hd", "autosave"}),
                         ("p2ep", {"english", "ep-hd", "autosave"}))
        self.assertEqual(setup.edition("ULJM06081", {"autosave"}), ("p2ep", {"autosave"}))
        for disc, options in [("NPJH50581", {"undub"}), ("ULES01557", {"portraits"}),
                              ("ULES01557", {"is-prompts"}), ("ULJM05759", {"is-hd"}),
                              ("ULJM06081", {"english"}), ("UNSUPPORTED", set())]:
            with self.subTest(disc=disc, options=options), self.assertRaises(ValueError):
                setup.edition(disc, options)

    def test_french_translation_requires_european_iso_and_separate_theatre_build(self):
        self.assertEqual(setup.edition("ULES01557", {"french", "autosave"}),
                         ("p2is", {"french", "autosave"}))
        self.assertEqual(setup.edition("ULES01557", set()), ("p2is", set()))
        with self.assertRaisesRegex(ValueError, "clean European"):
            setup.edition("ULUS10584", {"french"})
        with self.assertRaisesRegex(ValueError, "separately"):
            setup.edition("ULES01557", {"french", "theatre"})
        with self.assertRaisesRegex(ValueError, "does not belong"):
            setup.edition("ULJM06081", {"french"})

    def test_quest_detection_requires_all_eight_files(self):
        saves = self.home / "stick" / "PSP/SAVEDATA"
        saves.mkdir(parents=True)
        quests = saves.parent / "GAME/NPJH50329"
        quests.mkdir(parents=True)
        dump = self.home / "game.iso"
        for name in setup.QUEST_FILES[:-1]:
            (quests / name).touch()
        self.assertIsNone(setup.find_quests(dump, saves))
        (quests / setup.QUEST_FILES[-1]).touch()
        self.assertEqual(setup.find_quests(dump, saves), quests)
        self.assertIsNone(setup.find_quests(dump, None))

    def test_legacy_saves_import_without_overwriting_progress(self):
        source = self.home / "old" / "game/ms0/PSP/SAVEDATA/ULUS105840000"
        source.mkdir(parents=True)
        (source / ".p2_meta.txt").write_text("demo")
        (source / "P2PTUMI.SAV").write_bytes(b"first build")
        destination = self.home / "new"
        setup.import_player_saves(self.home / "old", destination, "p2is", None)
        saved = destination / source.name / "P2PTUMI.SAV"
        self.assertEqual(saved.read_bytes(), b"first build")
        saved.write_bytes(b"new progress")
        setup.import_player_saves(source, destination, "p2is", None)
        self.assertEqual(saved.read_bytes(), b"new progress")
        with self.assertRaisesRegex(ValueError, "No matching"):
            setup.import_player_saves(source, destination, "p2ep", None)

    def test_european_saves_import_from_an_earlier_build(self):
        # French builds use the European disc; updating the patch creates a new game folder.
        for name, metadata in (("ULES015570000", ".p2_meta.txt"), ("ULES015570001", "PARAM.SFO")):
            with self.subTest(metadata=metadata):
                old = self.home / name
                source = old / "game/ms0/PSP/SAVEDATA" / name
                source.mkdir(parents=True)
                (source / metadata).write_bytes(b"demo" if metadata == ".p2_meta.txt"
                                                else b"\0PSF" + struct.pack("<4I", 0x101, 20, 20, 0))
                (source / "P2PTUMI.SAV").write_bytes(b"progress")
                destination = self.home / "new"
                setup.import_player_saves(old, destination, "p2is", None)
                self.assertEqual((destination / name / "P2PTUMI.SAV").read_bytes(), b"progress")

    def test_corrupt_download_does_not_replace_existing_file(self):
        cached = self.home / "patch.zip"
        cached.write_bytes(b"original")
        with patch.dict(setup.SOURCES, {"test": {"url": "https://github.com/example/test.zip",
                                                "sha256": "0" * 64}}):
            with patch.object(setup, "response", return_value=cached.open("rb")):
                with self.assertRaisesRegex(ValueError, "SHA-256"):
                    setup.verified_download(self.home, "test", cached.name)
        self.assertEqual(cached.read_bytes(), b"original")

    def test_cached_visual_install_calls_only_missing_mods(self):
        game = self.home / "game"
        (game / "mods/308752").mkdir(parents=True)
        with patch.object(setup.p2_mods, "install_mod") as install:
            setup.install_visuals(SimpleNamespace(work=self.home), {"is-hd", "portraits", "autosave"}, game)
        install.assert_called_once_with("451629", game, None)
        self.assertIn("enabled=1", (game / "mods/autosave/autosave.ini").read_text(encoding="ascii"))

    def test_french_hd_installs_addon_after_base_pack(self):
        game = self.home / "game"
        game.mkdir()
        addon = self.home / "P2IS-HD-FR-v1.2.1.zip"
        addon.touch()
        calls = []

        def fake_install(mod_id, game_dir, variant=None, source=None):
            calls.append((mod_id, variant, source))

        with patch.object(setup, "verified_download", return_value=addon) as download:
            with patch.object(setup.p2_mods, "install_mod", side_effect=fake_install):
                setup.install_visuals(SimpleNamespace(work=self.home), {"is-hd", "french"}, game)
        download.assert_called_once_with(self.home / "Downloads", "is_hd_fr", "P2IS-HD-FR-v1.2.1.zip")
        self.assertEqual(calls, [("308752", None, None), ("is-hd-fr", None, addon)])

    def test_french_hd_manifest_is_pinned(self):
        entry = setup.SOURCES.get("is_hd_fr", {})
        self.assertEqual(
            entry.get("url"),
            "https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/releases/download/v1.2.1/P2IS-HD-FR-v1.2.1.zip",
        )
        self.assertRegex(entry.get("sha256", ""), r"^[0-9a-f]{64}$")

    def test_bootstrap_manifest_pins_zstd_fallback(self):
        zstd_entry = setup.SOURCES.get("zstd", {})
        self.assertRegex(zstd_entry.get("url", ""), r"^https://github\.com/facebook/zstd/releases/download/.+\.zip$")
        self.assertRegex(zstd_entry.get("sha256", ""), r"^[0-9a-f]{64}$")
        bootstrap_script = (Path(__file__).resolve().parents[1] / "tools" / "setup_bootstrap.ps1").read_text(
            encoding="utf-8"
        )
        self.assertIn("Unpack-ZstPackage", bootstrap_script)
        self.assertIn("Remove-Item -LiteralPath $staging", bootstrap_script)
        self.assertIn("Ensure-CaBundle", bootstrap_script)
        self.assertIn("$env:SSL_CERT_FILE", bootstrap_script)


if __name__ == "__main__":
    unittest.main()
