# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a game ZIP twice in a fresh Windows portable OBS directory."""
import argparse
import json
import math
import os
from pathlib import Path
import re
from zipfile import ZipFile

from PIL import Image, ImageOps

import installed


def manifest(game):
    # Match packageCapacity in src/session.hpp before reading untrusted ZIP data.
    capacity = 1024 * 1024
    if game.stat().st_size >= capacity:
        raise ValueError("Game ZIP must be smaller than 1 MiB")
    with ZipFile(game) as archive:
        if archive.namelist().count("manifest.json") != 1 or "main.js" not in archive.namelist():
            raise ValueError("Expected manifest.json and main.js at the root")
        with archive.open("manifest.json") as stream:
            data = stream.read(capacity + 1)
        if len(data) > capacity:
            raise ValueError("Oversized manifest")
    spec = json.loads(data.decode("utf8"))
    if type(spec.get("apiVersion")) is not int or spec["apiVersion"] != 3:
        raise ValueError("Expected API version 3")
    width, height = spec["width"], spec["height"]
    if not all(type(n) is int and 0 < n <= 8192 for n in (width, height)):
        raise ValueError("Invalid game dimensions")
    inputs = {}
    for key, value in spec.get("inputs", {}).items():
        kind = value["type"]
        if not key or kind not in ("audio", "video") or kind in inputs:
            raise ValueError("Expected at most one video and one audio input")
        inputs[kind] = key
    return inputs, min(1280 / width, 720 / height)


def verify(text, required):
    # The plugin resets completed in Game::assign before entering Running.
    # Read the counter at each stop, excluding the initial Ready session.
    runs = text.split("Broadcasteract running ")[1:]
    if len(runs) != 2:
        raise RuntimeError("Expected two game starts")
    for index, part in enumerate(runs, 1):
        end = re.search(r"Broadcasteract session status=(\d+) updates=(\d+)", part)
        if not end or end[1] != "0" or int(end[2]) == 0:
            raise RuntimeError(f"Run {index}: no successful session with updates")
        actions = re.findall(rf"ACT local run={index} (\S+) t=", part)
        reason = "natural-end" if "natural-end" in actions else "stop"
        print(f"Run {index}: updates=0 (start reset) -> {end[2]} (observed), {reason}")
        missing = required.difference(actions)
        if missing or reason not in actions or part.count("ACT captured ") != 2:
            raise RuntimeError(f"Run {index}: {reason}, incomplete actions/images: {sorted(missing)}")


def check(obs, game, png=None, tone_at=None):
    obs, game = obs.resolve(), game.resolve()
    work = obs / "act-test"
    config = obs / "config/obs-studio"
    exe = obs / "bin/64bit/obs64.exe"
    for path in (exe, obs / "portable_mode.txt", obs / "plugins/broadcasteract/broadcasteract.dll",
                 obs / "plugins/broadcasteract/broadcasteract-worker.exe"):
        if not path.is_file() or not path.resolve().is_relative_to(obs):
            raise ValueError(f"Expected dedicated portable OBS file: {path}")
    if os.path.lexists(config.parent) or os.path.lexists(work):
        raise ValueError("Refusing to reuse OBS configuration or act-test directory")
    inputs, scale = manifest(game)
    if ("video" in inputs) != (png is not None):
        raise ValueError("Provide --png exactly when the game declares a video input")
    if tone_at is not None and ("audio" not in inputs or not math.isfinite(tone_at) or tone_at < 0):
        raise ValueError("--tone-at requires an audio input and a nonnegative time in seconds")
    required = {"before", "after"}
    if png:
        with Image.open(png, formats=["PNG"]) as source:
            avatar = source.convert("RGBA")
        low, high = avatar.getchannel("A").getextrema()
        if low != 0 or high == 0:
            raise ValueError("Expected transparent background and visible pixels")
        avatar = ImageOps.contain(avatar.crop(avatar.getbbox()), (640, 720))
        frame = Image.new("RGBA", (1280, 720))
        frame.paste(avatar, ((640 - avatar.width) // 2, (720 - avatar.height) // 2))
        required.add("move")
    if tone_at is not None:
        required.update(("unmute", "mute"))
    work.mkdir()
    links = {}
    if png:
        frame.save(work / "left.png")
        links[inputs["video"]] = {"scene": "Motion", "source": "Player", "png": str(png.resolve())}
    if "audio" in inputs:
        links[inputs["audio"]] = None if tone_at is None else {
            "source": "Tone", "file": "tests/tone.aac", "unmuteAt": tone_at}
    (work / "inputs.json").write_text(json.dumps(links, ensure_ascii=False, indent=2), encoding="utf8")
    print(f"Game: {game}, inputs: {inputs}, Motion/Player: {png}, Tone: {tone_at}, output: {work}")
    video = png is not None
    compare_at = tone_at if tone_at is not None else (2 if "audio" in inputs else 0)
    settings = {"video": video, "compareAt": compare_at, "toneAt": -1 if tone_at is None else tone_at, "scale": scale}
    installed.prepare_scene(config, work, game, "local.lua", 1280, 720, motion=video, direct=False,
                            video=video, tone=tone_at is not None, settings=settings)

    def observe(screenshots, directory):
        for _, path in screenshots:
            print(path)
        verify(installed.obs_log(config), required)

    installed.run_obs(exe, config, work, ("--portable", "--multi"), observe, natural_end=True,
                      action_time=2 * compare_at, env={**os.environ, "ACT_AUDIO_DIAGNOSTICS": "1"})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--obs", type=Path, required=True, help="unused portable OBS root")
    parser.add_argument("--game", type=Path, required=True, help="API version 3 game ZIP")
    parser.add_argument("--png", type=Path, help="transparent video input")
    parser.add_argument("--tone-at", type=float, help="unmute tests/tone.aac for one second at this offset")
    check(**vars(parser.parse_args()))
