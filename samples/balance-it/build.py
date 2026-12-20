# SPDX-License-Identifier: GPL-2.0-or-later
"""Package the checked-in artwork without regenerating it on the build host."""
from pathlib import Path
import sys
import zipfile

root = Path(__file__).resolve().parent
files = ["manifest.json", "main.js"]
files += [f"images/{name}.png" for name in (
    "end", "mark", "sign", "soba", "spark", "town", "tray", "wait", "win", "wood0", "wood1")]
files += [f"audio/{name}.wav" for name in ("bell", "spill", "tap")]

output = Path(sys.argv[1])
output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(output, "x") as archive:
    archive.comment = (root.parents[1] / "LICENSE").read_bytes()
    for name in files:
        archive.writestr(zipfile.ZipInfo(name), (root / name).read_bytes(), zipfile.ZIP_DEFLATED)
