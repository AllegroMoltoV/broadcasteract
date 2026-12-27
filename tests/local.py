# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a game package twice in a fresh Windows portable OBS directory."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import sys
from zipfile import ZipFile

from PIL import Image, ImageOps

import installed


def manifest(game):
    if game.suffix.lower() != ".bactgame":
        raise ValueError("Select a .bactgame file.")
    # Match packageCapacity in src/session.hpp before reading untrusted ZIP data.
    capacity = 8 * 1024 * 1024
    if game.stat().st_size >= capacity:
        raise ValueError("Game Package must be smaller than 8 MiB")
    with ZipFile(game) as archive:
        if archive.namelist().count("manifest.json") != 1 or "main.js" not in archive.namelist():
            raise ValueError("Expected manifest.json and main.js at the root")
        with archive.open("manifest.json") as stream:
            entry = 2 * 1024 * 1024
            data = stream.read(entry + 1)
        if len(data) > entry:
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


def verify(text, required, moves, wait_end):
    if re.search(r"ACT local run=\d+ timeout t=", text):
        raise RuntimeError("Timed out waiting for natural end")
    results = []
    # The plugin resets completed in Game::assign before entering Running.
    # Read the counter at each stop, excluding the initial Ready session.
    runs = text.split("Broadcasteract running ")[1:]
    if len(runs) != 2:
        raise RuntimeError("Expected two game starts")
    for index, part in enumerate(runs, 1):
        end = re.search(r"Broadcasteract session status=(\d+) updates=(\d+)", part)
        if not end or end[1] != "0" or int(end[2]) == 0:
            raise RuntimeError(f"Run {index}: no successful session with updates")
        events = []
        for name, at in re.findall(rf"ACT local run={index} (\S+) t=([\d.]+)", part):
            event = {"action": name, "seconds": float(at)}
            if name == "move":
                event["x"] = moves[index - 1][1]
            events.append(event)
        actions = {event["action"] for event in events}
        reason = "natural-end" if "natural-end" in actions else "stop"
        print(f"Run {index}: updates=0 (start reset) -> {end[2]} (observed), {reason}")
        missing = required.difference(actions)
        if missing:
            raise RuntimeError(f"Run {index}: {reason}, incomplete actions: {sorted(missing)}")
        shots = [event for event in events if event["action"] in ("before", "after")]
        paths = re.findall(r"\[Lua: installed\.lua\] ACT captured ([^\r\n]+)\r?\n", part)
        if len(shots) != len(paths) or (wait_end is None and len(paths) != 2):
            raise RuntimeError(f"Run {index}: incomplete screenshots")
        for shot, path in zip(shots, paths):
            shot["image"] = "frames/" + Path(path).name
        results.append({"run": index, "updates": int(end[2]), "end": reason, "events": events})
    return results


def check(obs, game, png=None, tone_at=None, move=None, wait_end=None, capture_interval=None):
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
    if wait_end is None and (move or capture_interval is not None):
        raise ValueError("--move and --capture-interval require --wait-end")
    for value in (wait_end, capture_interval):
        if value is not None and (not math.isfinite(value) or value <= 0):
            raise ValueError("Deadline and capture interval must be positive finite seconds")
    if move and (not png or len(move) > 2):
        raise ValueError("Use one or two --move options with a video input")
    moves = move or [(1, 640)]
    if len(moves) == 1:
        moves = moves * 2
    if wait_end is not None:
        if png and any(not (0 < at < wait_end and -1280 <= x <= 1280) for at, x in moves):
            raise ValueError("Move before the deadline, X must be within one scene width")
        if tone_at is not None and tone_at + 1 >= wait_end:
            raise ValueError("Allow time for the full tone before the deadline")
    required = {"before", "stop" if wait_end is None else "natural-end"}
    if png or wait_end is None:
        required.add("after")
    if png:
        with Image.open(png, formats=["PNG"]) as source:
            avatar = source.convert("RGBA")
        low, high = avatar.getchannel("A").getextrema()
        if low != 0 or high == 0:
            raise ValueError("Expected transparent background and visible pixels")
        if move:
            if avatar.size != (1280, 720):
                raise ValueError("--move requires a 1280x720 PNG")
            frame = avatar
        else:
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
    if wait_end is not None:
        settings.update(deadline=wait_end, interval=capture_interval or 0.5)
        for i, (at, x) in enumerate(moves, 1):
            settings[f"at{i}"] = at
            settings[f"x{i}"] = x
    installed.prepare_scene(config, work, game, "local.lua", 1280, 720, motion=video, direct=False,
                            video=video, tone=tone_at is not None, settings=settings)

    results = []

    def observe(screenshots, directory):
        for _, path in screenshots:
            print(path)
        results.extend(verify(installed.obs_log(config), required, moves, wait_end))

    installed.run_obs(exe, config, work, ("--portable", "--multi"), observe, natural_end=True,
                      action_time=2 * (wait_end or compare_at),
                      env={**os.environ, "ACT_AUDIO_DIAGNOSTICS": "1"})
    (work / "runs.json").write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding="utf8")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--obs", type=Path, required=True, help="unused portable OBS root")
    parser.add_argument("--game", type=Path, required=True, help="API version 3 game package")
    parser.add_argument("--png", type=Path, help="transparent video input")
    parser.add_argument("--tone-at", type=float, help="unmute tests/tone.aac for one second at this offset")
    parser.add_argument("--wait-end", type=float, metavar="SECONDS", help="capture until natural end per run")
    parser.add_argument("--capture-interval", type=float, help="seconds between requests with --wait-end (default 0.5)")
    parser.add_argument("--move", type=float, nargs=2, action="append", metavar=("SECONDS", "X"),
                        help="shift a 1280x720 PNG with --wait-end; repeat for a different second run")
    check(**vars(parser.parse_args()))
