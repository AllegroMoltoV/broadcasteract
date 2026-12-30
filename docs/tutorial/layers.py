# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate editable source and one data-only add-on for the Layers exercise."""
import io
import json
import math
from pathlib import Path
import struct
import sys
import wave
from zipfile import ZipFile, ZIP_DEFLATED
import zlib


def png(w, h, pixel):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data))
    rows = b"".join(b"\0" + b"".join(bytes(pixel(x, y)) for x in range(w)) for y in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w,h,8,6,0,0,0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def tile(ice):
    def pixel(x,y):
        edge = min(x%40,y%40) < 2
        n = 10*((x//40+y//40)%2) - 16*edge
        return (24+n, (90 if ice else 50)+n, (134 if ice else 58)+n, 255)
    return png(160,120,pixel)


def actor(x,y,shirt):
    step, direction = x//20, y//24
    x, y = x%20, y%24
    if shirt:
        if 5 <= x <= 14 and 11 <= y <= 18:
            return (255,255,255,255) if shirt==1 or y<15 else (150,150,150,255)
    elif 4 <= x <= 15 and 2 <= y <= 10:
        if y<6 or direction==3 or (y==8 and x in [[7,12],[5],[14]][direction]):
            return 36,24,39,255
        return 255,206,161,255
    elif 19 <= y <= 21 and abs(x-(7+step*5))<2:
        return 45,29,47,255
    return 0,0,0,0


CODE = """// SPDX-License-Identifier: GPL-2.0-or-later
const stage = bundleSlot(), outfit = bundleSlot();
const colors = ["#ffce55","#80e9d0","#ff896b","#a4bbff"];
let frame = 0, floorTile, coat, label;
function start() {}
function update() {
    ++frame;
    if (frame === 1 || frame === 240) {
        stage.select("base","ice");
        outfit.select("base","plain");
        label = "Ice";
    }
    if (frame === 120) {
        if (game.packages.some(p => p.id === "wood")) {
            stage.select("wood","forest");
            label = "Forest";
        }
        outfit.select("base","stripe");
    }
    const scene = stage.poll(), wear = outfit.poll();
    floorTile = scene?.files.includes("tile.png") ? scene.image("tile.png") : null;
    const name = frame >= 120 && frame < 240 ? "stripe.png" : "plain.png";
    coat = wear?.files.includes(name) ? wear.image(name) : null;
    if (frame % 60 === 30) audio.play("tap.wav");
    if (frame === 360) game.end();
}
function render() {
    if (!floorTile || !coat) {
        draw.text(stage.error || outfit.error || "Loading",20,20,24);
        return;
    }
    const offset = frame % 60 < 20 ? 0 : frame % 60 - 19;
    for (let y=-offset; y<360; y+=120)
        for (let x=-offset; x<640; x+=160)
            draw.image(floorTile,x,y,160,120);
    for (let i=0; i<24; ++i)
        draw.image("dot.png", (i*89+frame)%640, (i*47)%360, 6,6, {opacity:0.5});
    for (let i=0; i<8; ++i) {
        const x=32+72*i, y=112+64*(i%2);
        const source=[20*(Math.floor(frame/8)%2),24*((i+Math.floor(frame/30))%4),20,24];
        draw.image("body.png",x,y,40,48,{source});
        draw.image(coat,x,y,40,48,{source,tint:colors[i%4]});
    }
    for (let i=0; i<19; ++i)
        draw.image("dot.png",16+12*i,332,9,10,{opacity:i*19<frame?1:0.25});
    draw.text(label,16,12,24);
}
function stop() {}
"""


def create(root):
    root.mkdir()
    src = root/'source'
    images = src/'images'
    images.mkdir(parents=True)
    (src/'audio').mkdir()
    spec = dict(gameId='example.layers', addonVersion=2, version='1')
    base = dict(spec, name='Layers', author='Broadcasteract', apiVersion=3, width=640, height=360,
                bundles=[dict(id=k, assets=[n+'.png']) for k,n in
                         [('ice','tile'), ('plain','plain'), ('stripe','stripe')]])
    (src/'manifest.json').write_text(json.dumps(base,indent=2), encoding='utf8')
    (src/'main.js').write_text(CODE, encoding='utf8')
    (images/'tile.png').write_bytes(tile(True))
    (images/'dot.png').write_bytes(png(1,1,lambda x,y:(255,255,255,255)))
    for index,name in enumerate(['body','plain','stripe']):
        (images/(name+'.png')).write_bytes(png(40,96,lambda x,y:actor(x,y,index)))
    buf = io.BytesIO()
    with wave.open(buf,'wb') as w:
        w.setparams((1,2,48000,0,'NONE',''))
        w.writeframes(b''.join(struct.pack('<h',round(4000*math.sin(math.tau*i/100)*(1-i/2400)))
                               for i in range(2400)))
    (src/'audio/tap.wav').write_bytes(buf.getvalue())
    with ZipFile(root/'Wood.bactaddon','x',ZIP_DEFLATED) as z:
        z.writestr('manifest.json',json.dumps(dict(spec,id='wood',name='Forest',
                   bundles=[dict(id='forest',assets=['tile.png'])])))
        z.writestr('images/tile.png',tile(False))


if __name__ == '__main__':
    create(Path(sys.argv[1]))
