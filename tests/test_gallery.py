# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the screenshot gallery."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from urllib.parse import quote

from PIL import Image

from gallery import generate


class GalleryTest(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.record = self.root / "runs.json"
        self.output = self.root / "gallery.html"
        (self.root / "frames").mkdir()
        self.files = ["frames/z #1.png", "frames/a&2.png", "frames/黒.png"]
        for name in self.files + ["frames/unused.png"]:
            Image.new("RGB", (16, 9)).save(self.root / name)
        self.runs = [
            {"run": 1, "end": "stop", "events": [
                {"action": "before", "seconds": 0.1, "image": self.files[0]},
                {"action": "move", "seconds": 0.2, "x": -230},
                {"action": "after", "seconds": 0.3, "image": self.files[1]},
                {"action": "stop", "seconds": 1}]},
            {"run": 2, "end": "natural-end", "events": [
                {"action": "before", "seconds": 0.1, "image": self.files[2]},
                {"action": "natural-end", "seconds": 1}]}]

    def render(self):
        self.record.write_text(json.dumps(self.runs), encoding="utf8")
        return generate(self.record).read_text(encoding="utf8")

    def test_record_order_and_original_links(self):
        html = self.render()
        first, second = html.split('id="run2"')
        a, b, c = [f'href="{quote(name)}"' for name in self.files]
        self.assertLess(first.index(a), first.index("-230 px"))
        self.assertLess(first.index("-230 px"), first.index(b))
        self.assertIn(c, second)
        self.assertIn("a&amp;2.png", first)
        self.assertNotIn("unused.png", html)
        with self.assertRaises(FileExistsError):
            generate(self.record)
        self.assertEqual(self.output.read_text(encoding="utf8"), html)

    def test_reject_missing_corrupt_and_external_images(self):
        (self.root / "frames/bad.png").write_bytes(b"invalid")
        for name in ("frames/missing.png", "frames/bad.png", "frames/../../outside.png",
                     "frames/..\\outside.png", "https://example.org/x.png"):
            with self.subTest(name=name):
                self.runs[1]["events"][0]["image"] = name
                with self.assertRaises(ValueError) as error:
                    self.render()
                self.assertIn(name, str(error.exception))
                self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
