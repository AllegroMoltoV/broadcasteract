# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a local screenshot gallery from tests/local.py output without starting OBS."""
import argparse
from html import escape
import json
import math
from pathlib import Path
from urllib.parse import quote

from PIL import Image


HEADER = """<!doctype html>
<html lang="ja"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>試験画像一覧 | Broadcasteract</title>
<style>
*{box-sizing:border-box}
body{background:#101723;color:#edf4ff;font:16px/1.55 system-ui;margin:0 auto;
     max-width:1560px;padding:clamp(14px,3vw,46px)}
header, h2, .meta{display:flex;align-items:baseline;flex-wrap:wrap;gap:8px 16px}
header{justify-content:space-between;border-bottom:1px solid #40526a;padding-bottom:16px}
h1,h2,p{margin:0}h1{font-size:1.55rem}h2{font-size:1.2rem;margin:28px 0 12px}
small,p,.file{color:#b7c8de;font-size:.86rem;font-weight:400}
nav a,b{color:#78ead6}nav a{margin-right:16px}a{color:inherit;text-underline-offset:4px}
ol{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,310px),1fr));
   gap:14px;list-style:none;margin:0;padding:0}
li{background:#1b283b;border-radius:10px;overflow:hidden;font-variant-numeric:tabular-nums}
li a{display:block;text-decoration:none}li:focus-within,li:hover{outline:2px solid #78ead6}
img{display:block;width:100%;height:auto}
.meta,.file,.action{padding:8px 12px}.meta{justify-content:space-between}
.file{display:block;padding-top:0;overflow-wrap:anywhere}
.action{background:#392f25;color:#ffcd89;font-size:.9rem}
</style>
<header><div><h1>試験画像一覧</h1><p>撮影要求と操作の経過時間を表示します。画像を選ぶと元のPNGを開けます。</p></div>
<nav><a href="#run1">初回</a><a href="#run2">再開後</a></nav></header>
"""

ACTIONS = {"wait": "待機", "unmute": "ミュート解除", "mute": "ミュート",
           "stop": "停止操作", "natural-end": "自然終了"}


def image_link(root, name):
    # local.py emits a single basename under frames, always with a forward slash.
    if not isinstance(name, str) or not name.startswith("frames/"):
        raise ValueError(f"Invalid screenshot reference: {name}")
    base = name[7:]
    if any(c in base for c in "/\\:\0") or not base.lower().endswith(".png"):
        raise ValueError(f"Invalid screenshot reference: {name}")
    path = root / name
    try:
        if path.resolve() != path:
            raise ValueError(f"Expected a regular screenshot: {name}")
        with Image.open(path, formats=["PNG"]) as image:
            image.verify()
        with Image.open(path, formats=["PNG"]) as image:
            image.load()
    except (OSError, SyntaxError, ValueError, Image.DecompressionBombError) as exc:
        raise ValueError(f"{name}: {exc}") from exc
    return f'<a href="{quote(name)}"><img src="{quote(name)}" alt="{escape(base)}">'


def number(value):
    if type(value) not in (float, int) or not math.isfinite(value):
        raise ValueError(f"Invalid event value: {value}")
    return value


def section(root, run, index):
    if run["run"] != index or run["end"] not in ("stop", "natural-end"):
        raise ValueError(f"Invalid run {index}")
    cards = []
    pending = []
    for event in run["events"]:
        action = event["action"]
        time = f'{number(event["seconds"]):.3f} 秒'
        if action in ("before", "after"):
            name = event["image"]
            link = image_link(root, name)
            cards.append(f'<li>{"".join(pending)}{link}<span class="meta">'
                         f'<b>#{len(cards)+1:02}</b>{time}</span>'
                         f'<span class="file">{escape(name[7:])}</span></a></li>')
            pending.clear()
        else:
            if "image" in event:
                raise ValueError(f"Unexpected screenshot for {action}")
            label = f'横移動 {number(event["x"]):+g} px' if action == "move" else ACTIONS[action]
            pending.append(f'<div class="action">{time}　{label}</div>')
    if not cards:
        raise ValueError(f"Run {index}: no screenshots")
    title = "初回" if index == 1 else "再開後"
    return (f'<section id="run{index}"><h2>{index}　{title}'
            f'<small>{len(cards)}枚 · {ACTIONS[run["end"]]}</small></h2>'
            f'<ol>{"".join(cards)}</ol>{"".join(pending)}</section>')


def generate(record):
    root = record.parent.resolve()
    if record.resolve() != root / record.name:
        raise ValueError("Expected a local runs.json file")
    runs = json.loads(record.read_text(encoding="utf-8"))
    if not isinstance(runs, list) or len(runs) != 2:
        raise ValueError("Expected two runs from local.py")
    content = "".join(section(root, run, i) for i, run in enumerate(runs, 1))
    output = root / "gallery.html"
    with output.open("x", encoding="utf-8") as stream:
        stream.write(HEADER + content + "</html>\n")
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("record", type=Path, help="path to act-test/runs.json")
    args = parser.parse_args()
    try:
        print(generate(args.record))
    except (OSError, ValueError, KeyError, TypeError, OverflowError) as error:
        parser.exit(1, f"Gallery: {error}\n")
