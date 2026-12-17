import struct
import unittest

from test_prepare_p2_iso import prep
import compare_scenes as scenes


class SceneComparison(unittest.TestCase):
    def test_overlapping_copy_and_long_run(self):
        self.assertEqual(scenes.unpack(b"\x01ab\x83\x01", 8), b"abababab")
        self.assertEqual(scenes.unpack(b"\x00x\xff\x00", 131), b"x" * 131)

    def test_invalid_streams(self):
        for data in (b"\x80\x00", b"\x02a", b"\x00a\x80", b"\x00x\x81\x00"):
            with self.assertRaises(ValueError):
                scenes.unpack(data, 4)

    def test_sections_and_labels(self):
        script = struct.pack("<6I", 24, 24, 1, 96, 96, 96) + b"START".ljust(72, b"\0")
        header = struct.pack("<11I", 10, 1, *([0] * 7), len(script), 0)
        raw = header.ljust(48, b"\0") + bytes(16) + script
        pos, section = scenes.sections(raw)[8]
        self.assertEqual(pos, 64)
        self.assertEqual(scenes.labels(section), (b"START",))
        with self.assertRaises(ValueError):
            scenes.sections(raw[:-1])
