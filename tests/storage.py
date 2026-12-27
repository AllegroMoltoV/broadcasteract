# SPDX-License-Identifier: GPL-2.0-or-later
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    game = Path(tmp) / "game.bactgame"
    with ZipFile(game, "w") as z:
        z.writestr("manifest.json", json.dumps(dict(apiVersion=3, name="Storage", author="example",
                                                   version="1", gameId="example", width=320, height=180)))
        z.writestr("main.js", r"""
const data = '\u5c71' + 'a'.repeat(16381);
function start() {
    if (storage.status() !== 'ready') throw Error();
    if (storage.load() !== null && storage.load() !== data) throw Error();
}
function update() {
    for (const s of ['a\0b', '', data + 'x']) {
        let refused = false;
        try { storage.save(s); } catch (e) { refused = e instanceof RangeError; }
        if (!refused) throw Error();
    }
    if (!storage.save('discard') || !storage.save(data) || storage.status() !== 'pending') throw Error();
}
function render(){}
function stop(){}
""")
    subprocess.run([sys.argv[1], sys.argv[2], Path(tmp) / "saves", game], check=True, timeout=35)
