# SPDX-License-Identifier: GPL-2.0-or-later
"""Build local media fixtures using only the Python standard library."""
import io
import json
import math
from pathlib import Path
import struct
import sys
import wave
import zipfile
import zlib

dest = Path(sys.argv[1])
dest.mkdir(exist_ok=True)
manifest = dict(apiVersion=3, version="1", name="Media", author="AllegroMoltoV",
                width=1280, height=720)
with zipfile.ZipFile(dest / "audio-only.bactgame", "w") as audio:
    audio.writestr("manifest.json", json.dumps(dict(manifest, inputs={"mic": {"type": "audio"}})))
    audio.writestr("main.js", "function start(){} function update(){} function render(){} function stop(){}")
for version in (1, 2):
    with zipfile.ZipFile(dest / f"legacy{version}.bactgame", "w") as legacy:
        legacy.writestr("manifest.json", json.dumps(dict(manifest, apiVersion=version,
                                                       inputs={"player": {"type": "video"}})))
        legacy.writestr("main.js", "function start(){} function update(){game.end()} function stop(){}")

buffer = io.BytesIO()
with wave.open(buffer, "wb") as sound:
    sound.setparams((1, 2, 48000, 0, "NONE", ""))
    sound.writeframes(b"".join(struct.pack("<h", round(6000 * math.sin(i * math.tau / 48)))
                               for i in range(4800)))

script = """
let frame = 0;
function start() {}
function update(dt) {
    if (frame++ % 30 === 0) audio.play("tone.wav");
}
function render() {
    draw.image("icon.png", 50, 80, 192, 192);
    draw.text("Score " + Math.floor((frame - 1) / 30), 280, 110, 84);
}
function stop() {}
"""
for name in ("media", "player", "broken", "exception", "tail", "double", "oversize", "duplicate", "traversal", "link", "absolute", "collision", "below", "many", "exact", "voices", "timing", "limit", "aggregate"):
    with zipfile.ZipFile(dest / (name + ".bactgame"), "w", zipfile.ZIP_DEFLATED) as z:
        m = manifest.copy()
        if name in ("player", "timing"):
            m["inputs"] = {"player": {"type": "video"}}
        if name == "broken":
            m["apiVersion"] = 2
        data = json.dumps(m)
        if name == "duplicate":
            data = '{"width": 640,' + data[1:]
        z.writestr("manifest.json", data)
        code = script
        if name == "timing":
            code = """
let n=0;
function start() {}
function update() {
    ++n;
    if (n === 1) audio.play("tone.wav");
    if (n === 10) game.end();
}
function render() { draw.image("icon.png", n, 0, 64, 64); }
function stop() { if (n !== 10) throw Error("early stop"); }
"""
        if name == "limit":
            code = """
let n=0;
function start() {
    if (typeof require !== "undefined" || typeof fetch !== "undefined" ||
        typeof std !== "undefined" || typeof os !== "undefined" ||
        typeof WebSocket !== "undefined") throw Error("unexpected host API");
}
function update() {
    if (n++) { game.end(); return; }
    for (let i=0;i<8;i++) audio.play("tone.wav");
}
function render() {
    for (let i=0;i<120;i++) draw.image("icon.png", i, 0, 64, 64);
}
function stop() {}
"""
        if name == "aggregate":
            for i in range(17):
                with io.BytesIO() as pcm:
                    with wave.open(pcm, "wb") as wav:
                        wav.setparams((1, 2, 48000, 0, "NONE", ""))
                        wav.writeframes(bytes(1000000))
                    z.writestr(f"audio/long{i}.wav", pcm.getvalue())
        if name == "exception":
            code = code.replace("frame = 0", "frame = 0; throw Error('test')")
        if name == "tail":
            code = code.replace('function render() {', 'function render() { draw.text("x", 0, 0, -1);')
        if name in ("below","many","exact"):
            # One sound, one image and the original label use three commands.
            code = code.replace('function render() {', 'function render() { for(let i=0;i<COUNT;i++) draw.text("1",0,0,16);'.replace("COUNT",str({"below":127,"exact":128,"many":129}[name]-3)))
        if name == "voices":
            code = code.replace('audio.play("tone.wav");', 'for(let i=0;i<9;i++) audio.play("tone.wav");')
        if name == "double":
            code = code.replace('audio.play("tone.wav");', '{audio.play("tone.wav");audio.play("tone.wav");}')
        z.writestr("main.js", code)
        z.write(".soko-kun/logo.png", "images/icon.png")
        z.writestr("audio/tone.wav", buffer.getvalue())
        if name == "oversize":
            z.writestr("images/huge.png", bytes(2 * 1024 * 1024 + 1))
        if name == "traversal":
            z.writestr("../main.js", code)
        if name == "absolute":
            z.writestr("C:/main.js", code)
        if name == "collision":
            z.write(".soko-kun/logo.png", "images/ICON.png")
        if name == "link":
            link = zipfile.ZipInfo("images/link.png")
            link.create_system = 3
            link.external_attr = 0o120777 << 16
            z.writestr(link, "icon.png")


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def png(w, h):
    header = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(bytes((4 * w + 1) * h))) + chunk(b"IEND", b""))


with zipfile.ZipFile(dest / "combined.bactgame", "w") as z:
    z.writestr("manifest.json", json.dumps(dict(manifest, inputs={
        "voice": {"type": "audio"}, "player": {"type": "video", "display": "manual"}})))
    z.writestr("images/dot.png", b"\x89PNG\r\n\x1a\n"
               + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
               + chunk(b"IDAT", zlib.compress(b"\0\xff\xff\xff\xff")) + chunk(b"IEND", b""))
    z.writestr("main.js", """
    let ball, level, s;
    function start(){
        physics.createWorld({gravityY:0});
        ball=physics.createBody({x:800,y:100,radius:10});
    }
    function update(){
        level=input("voice").levels();
        if(input("player").alphaAt(300,300)<0.5) throw Error("mask");
        physics.step();
        s=physics.state(ball);
    }
    function render(){
        draw.save();draw.translate(s.x,s.y);draw.rotate(Math.PI/2);
        draw.save();draw.scale(2,1);draw.image("dot.png",0,0,40,20);draw.restore();
        draw.video("player",0,0,128,72);draw.text("A",160,0,36);draw.restore();
        draw.image("dot.png",20,20,20,20);
        draw.text([level.available,level.rms,level.peak].join(","),30,600,24);
        draw.translate(23,34);
    }
    function stop(){}
    """)


for name, w, h in (("pixels_below", 8192, 1023), ("pixels", 8192, 1024), ("height", 8192, 1025), ("width", 8193, 1),
                   ("pcm", 0, 0), ("pcm_over", 0, 0)):
    with zipfile.ZipFile(dest / (name + ".bactgame"), "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.json", json.dumps(manifest))
        z.writestr("main.js", "function start(){} function update(){game.end()} function render(){} function stop(){}")
        if w:
            z.writestr("images/image.png", png(w, h))
        else:
            with io.BytesIO() as pcm:
                with wave.open(pcm, "wb") as wav:
                    wav.setparams((1, 2, 48000, 0, "NONE", ""))
                    wav.writeframes(bytes(1024 * 1024 + (2 if name == "pcm_over" else 0)))
                z.writestr("audio/long.wav", pcm.getvalue())


# Isolate one bound per failing package. All variants share valid baseline data.
for case in ("edge", "wide", "assets", "rate_low", "rate_high", "filename", "text",
             "coord", "font", "surface", "heap", "stack", "id_max", "id_over"):
    spec = dict(manifest, width=8193 if case == "wide" else 8192, height=1)
    if case.startswith("id_"):
        spec["inputs"] = {"a" * (128 if case == "id_over" else 127): {"type": "video"}}
    statement = {
        "text": 'draw.text("a".repeat(128),0,0,12)',
        "coord": 'draw.text("a",65537,0,12)',
        "font": 'draw.text("a",0,0,257)',
        "surface": 'draw.text("W".repeat(127),0,0,256)',
        "heap": "new ArrayBuffer(67108865)",
        "stack": "(function recurse(){recurse()})()",
    }.get(case, 'draw.text("a".repeat(127),-65536,65536,12);draw.text("A",0,0,256)')
    with zipfile.ZipFile(dest / (case + ".bactgame"), "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.json", json.dumps(spec))
        z.writestr("main.js", "let n=0;function start(){} function stop(){} function update(){if(n++)game.end()}"
                   + "function render(){" + statement + ";}")
        for i in range(65 if case == "assets" else 64):
            name = str(i).zfill(124 if case == "filename" else 123)
            rate = (7999 if case == "rate_low" else 8000) if i == 0 else (
                192001 if case == "rate_high" else 192000)
            with io.BytesIO() as pcm:
                with wave.open(pcm, "wb") as wav:
                    wav.setparams((1, 2, rate, 0, "NONE", ""))
                    wav.writeframes(bytes(16))
                z.writestr(f"audio/{name}.wav", pcm.getvalue())


for size in (8388607, 8388608):
    path = dest / f"zip{size}.bactgame"
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("manifest.json", json.dumps(manifest))
        z.writestr("main.js", "function start(){} function stop(){} function update(){game.end()} function render(){}"
                   + " " * 1038000)
        for i in range(7):
            pcm = io.BytesIO()
            with wave.open(pcm, "wb") as wav:
                wav.setparams((1, 2, 48000, 0, "NONE", ""))
                wav.writeframes(bytes(1048576))
            z.writestr(f"audio/padding{i}.wav", pcm.getvalue())
    with zipfile.ZipFile(path, "a") as z:
        z.comment = b"x" * (size - path.stat().st_size)
    assert path.stat().st_size == size

with zipfile.ZipFile(dest / "outer.bactgame", "w") as outer:
    outer.write(dest / "combined.bactgame", "Example.bactgame")
