# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a MIDI exercise using only the Python standard library."""
import io
import json
import math
import struct
import wave
from pathlib import Path
from zipfile import ZipFile, ZipInfo


def exercise():
    # 500 ticks per quarter at 120 bpm. Repeat one key every second.
    # Channel 1 starts at 0 ms and channel 3 at 500 ms.
    track = bytes.fromhex(
        "00 ff 51 03 07 a1 20 "
        "00 90 51 60 82 2c 80 51 00 "
        "81 48 92 51 60 82 2c 82 51 00 "
        "81 48 ff 2f 00")
    score = struct.pack(">4sIHHH4sI", b"MThd", 6, 0, 1, 500, b"MTrk", len(track)) + track

    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setparams((1, 2, 48000, 0, "NONE", ""))
        # 44 cycles in 50 ms. The loop sustains a 300 ms note.
        w.writeframes(b"".join(struct.pack("<h", round(9000 * math.sin(
            2 * math.pi * 880 * i / 48000))) for i in range(2400)))

    manifest = dict(name="MIDI", version="1", author="Broadcasteract",
                    apiVersion=3, width=640, height=360, inputs={},
                    music=dict(tones=dict(pipe=dict(sample="pipe.wav", rootNote=81,
                                                    loopStart=0, loopEnd=2400))))
    code = """// SPDX-License-Identifier: GPL-2.0-or-later
let frame;
function start() { frame = 0; }
function update(dt) {
  ++frame;
  if (frame === 1) music.play("stage.mid", {loop:true, parts:[1], tones:{1:"Soft", 3:"Lead"}});
  if (frame === 60) music.enable(3, true);
  if (frame === 120) music.play("stage.mid", {loop:true, parts:[1,3], tones:{1:"Soft", 3:"pipe"}});
  if (frame === 180) music.enable(3, false);
  if (frame === 210) music.stop();
  if (frame === 240) game.end();
}
function render() {
  const label = frame < 60 ? "Soft" : frame < 120 ? "Soft + Lead" :
                frame < 180 ? "Soft + WAV" : frame < 210 ? "Soft" : "Stop";
  draw.text(label, 32, 72, 52);
}
function stop() {}
"""
    return {"manifest.json": json.dumps(manifest, indent=2).encode(),
            "main.js": code.encode(), "music/stage.mid": score,
            "audio/pipe.wav": buf.getvalue()}


def pack(files):
    buf = io.BytesIO()
    with ZipFile(buf, "w") as archive:
        for name, data in files.items():
            archive.writestr(ZipInfo(name), data)
    return buf.getvalue()


if __name__ == "__main__":
    directory = Path("MidiLab")
    directory.mkdir()
    files = exercise()
    for name, data in files.items():
        path = directory / "source" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    (directory / "MidiLab.bactgame").write_bytes(pack(files))
