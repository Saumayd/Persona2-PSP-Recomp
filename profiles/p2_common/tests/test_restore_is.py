import io
import struct
import unittest
from unittest.mock import patch as mock_patch

from test_prepare_p2_iso import prep
import restore_is as patch


def script(body):
    return struct.pack("<6I", 24, 24, 1, 96, 96, 96) + b"START".ljust(72, b"\0") + body


class RestoreIS(unittest.TestCase):
    def test_article_and_following_message(self):
        end = b"\x02\x11\x03\x11"
        source = script(b"\x20\x11t\0h\0e\0\x01\x11" + patch.NAME + end + b"NEXT")
        result = patch.dialogue(44, source, script(patch.JP_NAME))
        self.assertEqual(result, script(b"\x01\x11" + patch.ORIGINAL + end + bytes(8) + b"NEXT"))
        with self.assertRaises(ValueError):
            patch.dialogue(44, source, script(b""))

    def test_titles_survive(self):
        source = script((b'"\0' + patch.NAME) * 4 + (b" \0" + patch.NAME) * 2)
        result = patch.dialogue(139, source, script(patch.JP_NAME * 4))
        self.assertEqual(result.count(patch.NAME), 2)
        self.assertEqual(result.count(patch.ORIGINAL), 4)

    def test_capacity_guard(self):
        target = io.BytesIO(b"untouched")
        with self.assertRaises(ValueError):
            patch.write_slot(target, 0, 4, b"message")
        self.assertEqual(target.getvalue(), b"untouched")

    def test_compression_retry(self):
        target = io.BytesIO()
        with mock_patch.object(patch.gzip, "compress", return_value=bytes(65)):
            patch.write_slot(target, 0, 64, b"scene" * 100)
        self.assertEqual(len(target.getvalue()), 64)
        self.assertEqual(patch.gzip.decompress(target.getvalue()), b"scene" * 100)

    def test_run_decoding(self):
        self.assertEqual(patch.expand_runs(b"\x01ab\x80z"), b"abzzz")
        with self.assertRaises(ValueError):
            patch.expand_runs(b"\x03a")

    def test_palette_and_scaling(self):
        gim = bytearray(38096)
        gim[:4] = b"MIG."
        struct.pack_into("<4H", gim, 68, 5, 0, 192, 192)
        frame = bytearray(10240)
        frame[2] = 31
        frame[512] = 1
        result = patch.portrait(gim, frame)
        self.assertEqual(result[128:131], b"\1\1\0")
        self.assertEqual(result[320:323], b"\1\1\0")
        self.assertEqual(result[-1024:-1016], bytes(4) + b"\xff\0\0\xff")
