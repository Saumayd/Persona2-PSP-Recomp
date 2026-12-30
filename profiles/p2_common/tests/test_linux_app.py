import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from test_prepare_p2_iso import make_iso
import linux_app as app
import linux_pspdecrypt as helper


class AppTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="P2 Linux ")
        self.addCleanup(directory.cleanup)
        self.work = Path(directory.name)

    def test_command_with_patches_and_decryptors(self):
        iso = self.work / "disc $(test).iso"
        saves = self.work / "old stick"
        psx = self.work / "slps.bin"
        with patch.object(app.shutil, "which", return_value=None):
            args = app.build_command(
                iso, saves, "", self.work, patches=["is-hd", "uncensored", "autosave"], psx_bin=psx
            )
            self.assertIn(str(iso), args)
            self.assertIn(str(saves), args)
            self.assertIn("--patches", args)
            self.assertIn("autosave,is-hd,uncensored", args)
            self.assertIn("--psx-bin", args)
            self.assertIn(str(psx), args)
            self.assertTrue(args[-1].endswith("linux_pspdecrypt.py"))
        args = app.build_command(
            iso, "", "", self.work, py_script="/opt/dec.py", py_interp="/usr/bin/python3"
        )
        self.assertIn("--python-decrypt-script", args)
        self.assertIn("/opt/dec.py", args)
        self.assertIn("--python-decrypt-interpreter", args)
        self.assertNotIn("--pspdecrypt", args)

    def test_patch_compatibility_and_video_test_env(self):
        self.assertTrue(app.is_patch_compatible("ULUS10584|ULES01557", "p2is", "ULES01557", False))
        self.assertFalse(app.is_patch_compatible("ULUS10584", "p2is", "ULES01557", False))
        self.assertFalse(app.is_patch_compatible("ULUS10584|ULES01557", "p2is", "ULUS10584", True))
        env = app.video_test_env({"P2_SW_GPU": "1", "KEEP": "yes"}, "P2_VULKAN")
        self.assertEqual(env["P2_VULKAN"], "1")
        self.assertNotIn("P2_SW_GPU", env)
        self.assertEqual(env["P2_SAFE_VIDEO"], "1")
        self.assertEqual(env["P2_AA"], "0")
        self.assertEqual(env["KEEP"], "yes")

    def test_backup_saves_zip_and_distro_hint(self):
        exe = self.work / "p2is-0123456789abcdef/build/bin/p2is"
        save_dir = exe.parent / "game/ms0/PSP/SAVEDATA/ULUS105840000"
        auto_dir = exe.parent / "game/ms0/PSP/AUTOSAVE"
        save_dir.mkdir(parents=True)
        auto_dir.mkdir(parents=True)
        (save_dir / "P2PTUMI.SAV").write_bytes(b"slot")
        (auto_dir / "latest.p2s").write_bytes(b"auto")
        out_zip = self.work / "backup.zip"
        self.assertEqual(app.backup_saves_zip(exe, out_zip), 2)
        import zipfile
        with zipfile.ZipFile(out_zip) as zf:
            self.assertEqual(
                sorted(zf.namelist()),
                ["AUTOSAVE/latest.p2s", "SAVEDATA/ULUS105840000/P2PTUMI.SAV"],
            )
        hint = app.distro_install_hint(["xdelta3"])
        self.assertIn("xdelta3", hint)

    def test_restore_migrate_shortcut_and_update_parser(self):
        src_exe = self.work / "p2is-0123456789abcdef/build/bin/p2is"
        dst_exe = self.work / "p2is-fedcba9876543210/build/bin/p2is"
        save_dir = src_exe.parent / "game/ms0/PSP/SAVEDATA/ULUS105840000"
        save_dir.mkdir(parents=True)
        (save_dir / "P2PTUMI.SAV").write_bytes(b"v1")
        out_zip = self.work / "saves.zip"
        self.assertEqual(app.backup_saves_zip(src_exe, out_zip), 1)
        self.assertEqual(app.restore_saves_zip(dst_exe, out_zip, overwrite=False), 1)
        self.assertEqual(app.restore_saves_zip(dst_exe, out_zip, overwrite=False), 0)
        self.assertEqual(app.restore_saves_zip(dst_exe, out_zip, overwrite=True), 1)
        dst_save = dst_exe.parent / "game/ms0/PSP/SAVEDATA/ULUS105840000/P2PTUMI.SAV"
        dst_save.write_bytes(b"newer")
        self.assertEqual(app.migrate_saves(src_exe, dst_exe, overwrite=False), 0)
        self.assertEqual(dst_save.read_bytes(), b"newer")
        self.assertEqual(app.migrate_saves(src_exe, dst_exe, overwrite=True), 1)
        self.assertEqual(dst_save.read_bytes(), b"v1")

        desk = self.work / "Desktop"
        shortcut = app.create_desktop_shortcut("Innocent Sin · 89abcdef", dst_exe, desktop_dir=desk)
        self.assertTrue(shortcut.is_file())
        text = shortcut.read_text(encoding="utf-8")
        self.assertIn(f'Exec="{dst_exe}"', text)
        self.assertIn(f"Path={dst_exe.parent}", text)

        payload = '[{"tag_name": "v1.2.1"}, {"tag_name": "linux-v1.3.0", "html_url": "https://example/1"}, {"tag_name": "linux-v1.2.1"}]'
        parsed = app.parse_latest_linux_release(payload)
        self.assertEqual(parsed, ((1, 3, 0), "https://example/1"))
        self.assertTrue(app.is_newer_version((1, 2, 1), parsed[0]))
        self.assertFalse(app.is_newer_version((1, 3, 0), parsed[0]))

    def test_helper_download_once(self):
        def run(cmd, cwd, **kwargs):
            if cmd[0] == "make":
                (cwd / "pspdecrypt").touch()
        with patch.object(helper.subprocess, "run", side_effect=run) as mock:
            exe = helper.prepare(self.work)
            self.assertEqual(helper.prepare(self.work), exe)
            self.assertEqual(mock.call_count, 4)
            self.assertIn(helper.REVISION, mock.call_args_list[1].args[0])

    def test_gui(self):
        try:
            root = app.tk.Tk()
        except app.tk.TclError as exc:
            self.skipTest(str(exc))
        root.withdraw()
        self.addCleanup(root.destroy)
        with patch.dict(os.environ, {"P2_NO_UPDATE_CHECK": "1"}):
            gui = app.App(root, self.work)
        root.update_idletasks()
        iso = self.work / "my dump.iso"
        iso.write_bytes(b"invalid")
        gui.select("iso", str(iso))
        self.assertEqual(gui.start["state"], "disabled")
        for profile, disc in [("p2is", "ULUS-10584"), ("p2ep", "ULJM-06081")]:
            make_iso(iso, disc, b"fixture")
            gui.select("iso", str(iso))
            self.assertIn(app.TITLES[profile], gui.detected["text"])
            self.assertEqual(gui.start["state"], "normal")
            self.assertTrue(gui.patch_rows["autosave"]["var"].get())
            self.assertEqual(gui.patch_rows["theatre"]["check"]["state"], "disabled")
            self.assertEqual(gui.patch_rows["english"]["check"]["state"], "disabled")
            if disc == "ULUS-10584":
                gui.patch_rows["portraits"]["var"].set(True)
                gui._on_patch_toggle("portraits")
                self.assertTrue(gui.patch_rows["is-hd"]["var"].get())
            game = self.work / (profile + "-0123456789abcdef") / "build/bin" / profile
            game.parent.mkdir(parents=True)
            game.touch(mode=0o755)
            self.assertNotIn(game, app.available(self.work).values())
            gui.lines = []
            gui.events.put("##step|66|Building")
            gui.events.put("Ready: " + str(game))
            gui.events.put(0)
            gui.poll()
            self.assertEqual(gui.bar["value"], 100)
            with patch.object(app.subprocess, "Popen") as run:
                gui.play.invoke()
                run.assert_called_once_with([str(game)], cwd=game.parent, start_new_session=True)
        self.assertEqual(len(app.available(self.work)), 2)
        gui.cancelled = True
        gui.finish(-15)
        self.assertIn("cancelled", gui.status["text"])
        with self.assertRaises(ValueError):
            app.completed_path(self.work, str(self.work / "other"))
