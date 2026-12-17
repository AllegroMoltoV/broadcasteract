# SPDX-License-Identifier: GPL-2.0-or-later
"""Create the game ZIP from the two source files and original procedural art."""
from pathlib import Path
import io
import math
import struct
import sys
import wave
import zipfile
from PIL import Image, ImageDraw, ImageOps

root = Path(__file__).resolve().parent
ink, white, mint, gold, red = "#141431", "#fffce8", "#59ffcd", "#ffdf49", "#ff4864"
files = {n: (root / n).read_bytes() for n in ("manifest.json", "main.js")}
decoded = 0


def save(name, im):
    global decoded
    out = io.BytesIO()
    im.save(out, "PNG", optimize=True)
    files["images/" + name + ".png"] = out.getvalue()
    decoded += im.width * im.height * 4


# Each hex digit encodes a four-pixel row of the lettering.
letters = dict(A="699f999", C="7888887", D="e99999e", E="f88e88f", G="788b997",
               I="e44444e", L="888888f", M="9ff9999", N="9ddbb99", O="6999996",
               P="e99e888", R="e99ea99", S="788611e", T="f666666", U="9999996",
               V="9999996", W="9999ff9", Y="9996666")
letters.update({"!": "6666606", " ": "0000000", "V": "9999966"})


def label(draw, word, x, y, unit, color):
    for letter in word:
        for row, line in enumerate(letters[letter]):
            for col in range(4):
                if int(line, 16) & (8 >> col):
                    a = x + col * unit + (6 - row) * unit // 5
                    b = y + row * unit
                    draw.rectangle((a, b, a+unit-1, b+unit-1), fill=color)
        x += unit * 5


def badge(name, word, w, h, accent, unit):
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    for offset, color in [(6, ink), (0, white)]:
        d.polygon([(19, offset), (w-1, offset), (w-20, h-8+offset), (0, h-8+offset)], color)
    d.polygon([(23, 5), (w-7, 5), (w-24, h-13), (7, h-13)], ink)
    if name == "hud":
        d.polygon([(26, 9), (271, 9), (255, 90), (11, 90)], accent)
        label(d, word, 31, 32, unit, ink)
        for i in range(3):
            d.rectangle((281+i*12, 83, 288+i*12, 87), mint)
    else:
        label(d, word, (w-len(word)*5*unit)//2, (h-8-7*unit)//2, unit, accent)
        for i in range(2):
            for x in (32+14*i, w-60+14*i):
                d.polygon([(x, h//2+14), (x+8, h//2-22), (x+16, h//2-22), (x+8, h//2+14)], accent)
    save(name, im)


badge("hud", "DODGE IT!", 420, 108, gold, 5)
badge("wait", "WAITING", 514, 88, white, 8)
badge("clear", "CLEAR!", 640, 160, mint, 15)
badge("over", "GAME OVER", 640, 160, red, 11)
for name, color in [("on", gold), ("off", "#484768")]:
    im = Image.new("RGBA", (44, 14))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, 43, 13), 5, color, ink, 3)
    save(name, im)

im = Image.new("RGBA", (96, 64))
d = ImageDraw.Draw(im)
for dx in [0, 38]:
    d.polygon([(dx, 0), (dx+29, 0), (dx+57, 32), (dx+29, 63), (dx, 63), (dx+25, 32)], ink)
    d.polygon([(dx+10, 5), (dx+26, 5), (dx+50, 32), (dx+26, 58), (dx+10, 58), (dx+32, 32)], gold)
save("right", im)
save("left", ImageOps.mirror(im))

for name in ("sight", "point", "wave", "burst"):
    n = dict(sight=384, point=64, wave=480, burst=320)[name]
    im = Image.new("RGBA", (n, n))
    d = ImageDraw.Draw(im)
    c = n // 2
    if name == "point":
        for r, color in [(31, ink), (25, white), (18, red)]:
            d.ellipse((c-r, c-r, c+r, c+r), color)
    elif name == "sight":
        for a in range(0, 360, 90):
            for pad, width, color in [(20, 28, ink), (26, 16, gold), (48, 4, white)]:
                d.arc((pad, pad, n-pad, n-pad), a+9, a+81, color, width)
            for r, width, color in [(53, 24, ink), (47, 12, red)]:
                def axis(u):
                    return (c+round(u*math.cos(math.radians(a))), c+round(u*math.sin(math.radians(a))))
                d.line([axis(c-2), axis(c-r)], color, width)
    else:
        for j in range(12):
            a = j*30
            d.arc((9, 9, n-9, n-9), a, a+21, ink, 16)
            d.arc((13, 13, n-13, n-13), a, a+21, mint if name=="wave" else red, 8)
        if name == "burst":
            for a in (78, 242):
                d.line([(78, a), (242, 320-a)], ink, 40)
                d.line([(78, a), (242, 320-a)], red, 24)
    save(name, im)


def sound(name, notes, length):
    global decoded
    rate = 48000
    count = int(rate * length)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        for hz in notes:
            pcm = bytearray()
            for i in range(count):
                t = i/rate
                phase = math.tau * hz * t
                gain = min(1, t/.005) * (1-i/count)**1.6
                pcm.extend(struct.pack("<h", int(8900*gain*(math.sin(phase)+.18*math.sin(2*phase)))))
            out.writeframes(pcm)
            decoded += len(pcm)
    files["audio/" + name + ".wav"] = buf.getvalue()


sound("ping", [880], .15)
sound("clear", [659, 988, 1318], .11)
sound("out", [392, 311, 196], .18)

dest = Path(sys.argv[1])
dest.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(dest, "w") as z:
    # An extra file would violate the game ZIP format.
    z.comment = (root.parents[1] / "LICENSE").read_bytes()
    for name, data in files.items():
        assert 0 < len(data) <= 2**20
        z.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED)
expanded = sum(map(len, files.values()))
size = dest.stat().st_size
print(f"zip={size} expanded={expanded} decoded={decoded} assets={len(files)-2}")
assert size < 2**20 and max(decoded, expanded) <= 8*2**20 and len(files)-2 <= 32
