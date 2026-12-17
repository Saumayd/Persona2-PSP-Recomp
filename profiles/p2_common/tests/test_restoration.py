import gzip
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from test_prepare_p2_iso import prep
import restoration as r


class Restoration(unittest.TestCase):
    def test_key(self):
        self.assertEqual(r.music_key(b"hello"), "11831194018420276491")
        self.assertEqual(r.music_key(b"X"*512), r.music_key(b"X"*512+b"ignore"))

    def test_revisions_and_copy(self):
        raw = b"example message"
        with tempfile.TemporaryDirectory() as tmp:
            src, plan, out = [Path(tmp) / n for n in ("input.iso", "plan.json", "out.iso")]
            original = b"start" + gzip.compress(raw).ljust(128, b"\0") + b"end"
            src.write_bytes(original)
            event = dict(slot=3, offset=5, capacity=128)
            manifest = dict(disc="ULUS10584", iso_sha256=prep.sha256_file(src), slot=3,
                            event_sha256=hashlib.sha256(raw).hexdigest(),
                            edits=[dict(offset=0, before="65", after="45")])
            with patch.object(r, "scan", return_value=dict(disc="ULUS10584", events=[event])):
                plan.write_text(json.dumps(manifest))
                r.restore(src, plan, out)
                self.assertEqual(r.event_bytes(io.BytesIO(out.read_bytes()), event), b"Example message")
                self.assertEqual(src.read_bytes(), original)
                with self.assertRaises(FileExistsError):
                    r.restore(src, plan, out)
                manifest["iso_sha256"] = "0"*64
                plan.write_text(json.dumps(manifest))
                with self.assertRaises(ValueError):
                    r.restore(src, plan, out)

    def test_guardrails(self):
        for before, after, count in [("00", "02", 128), ("61", "4243", 128), ("61", "62", 1)]:
            with self.assertRaises(ValueError):
                r.revised_event(b"abc", [dict(offset=0, before=before, after=after)], count)
        with self.assertRaises(ValueError):
            r.event_bytes(io.BytesIO(gzip.compress(b"abc") + b"other"), dict(offset=0, capacity=128))
