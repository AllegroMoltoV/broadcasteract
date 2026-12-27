# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a timing game and two independent data packs using just Python."""
import json
import math
from pathlib import Path
import struct
import sys
from zipfile import ZipFile, ZIP_DEFLATED
import zlib

here = Path(__file__).resolve().parent
target = Path(sys.argv[1])
target.mkdir(parents=True, exist_ok=True)
license_text = (here.parents[1] / "LICENSE").read_bytes()
with (target / "LICENSE").open("xb") as license_file:
    license_file.write(license_text)


def png(w, h, pixel):
    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload +
                struct.pack(">I", zlib.crc32(tag + payload)))

    rows = b"".join(b"\0" + b"".join(bytes(pixel(x, y)) for x in range(w)) for y in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def backdrop(tint, density):
    def pixel(x, y):
        if y > 79 + 6 * math.sin(density * x * .07) + 2 * math.sin(x * .4):
            return (12, 14, 34)
        if y > 63 + 7 * math.sin(x * .12):
            return tuple(v // 2 for v in tint)
        if (x * 43 + y * 111 + x * y) % 353 == 0:
            return (239, 222, 193)
        return tuple(10 + v * (y + 25) // 110 for v in tint)
    return png(160, 90, pixel)


base = dict(gameId="example.sky-paths", addonVersion=2, version="1.0.0")
with ZipFile(target / "Sky-Paths.bactgame", "x", ZIP_DEFLATED) as z:
    z.comment = license_text
    z.writestr("manifest.json", json.dumps(dict(base, name="Sky Paths", author="Broadcasteract",
                                                apiVersion=3, width=640, height=360)))
    z.write(here / "main.js", "main.js")
    z.writestr("images/sky.png", backdrop((47, 80, 153), 1))
    z.writestr("images/light.png", png(1, 1, lambda x, y: (255, 242, 184)))
    z.writestr("images/dark.png", png(1, 1, lambda x, y: (20, 16, 40)))

for name, period, tint, density in [("Ridge", 90, (127, 56, 112), 3), ("Marsh", 150, (29, 122, 115), .6)]:
    with ZipFile(target / (name + ".bactaddon"), "x", ZIP_DEFLATED) as z:
        z.writestr("manifest.json", json.dumps(dict(base, name=name, id=name.lower(), bundles=[dict(id="route",assets=["sky.png"],data="data/route.json",
            metadata=dict(name=name,type="stage",recordId=name.lower()))])))
        z.writestr("data/route.json", json.dumps(dict(period=period)))
        z.writestr("images/sky.png", backdrop(tint, density))
