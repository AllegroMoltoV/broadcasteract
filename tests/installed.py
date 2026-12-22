# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the packaged plugin in a fresh OBS profile using the actual rendered frames."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import uuid

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageStat

ROOT = Path(__file__).resolve().parents[1]
MOTION_CASES = ("swap", "swap-skip", "shift", "shift-skip")


def prepare(config, work, game, balance, spin, motion_case=None):
    if motion_case is not None and (balance or spin or motion_case not in MOTION_CASES):
        raise ValueError("Expected a Dodge It! motion comparison")
    script = "spin.lua" if spin else "balance.lua" if balance else "installed.lua"
    work.mkdir(parents=True, exist_ok=True)
    if motion_case:
        if motion_case.startswith("shift"):
            (work / "shift").touch()
        if motion_case.endswith("-skip"):
            (work / "skip").touch()
    width, height = (1280, 720) if balance or spin else (1920, 1080)
    if balance or spin:
        image = Image.new("RGBA", (width, height))
        ImageDraw.Draw(image).ellipse((537, 120, 743, 413), fill="blue")
        image.save(work / "left.png")
    else:
        for side, x in (("left", 400), ("right", 1300)):
            image = Image.new("RGBA", (1920, 1080))
            ImageDraw.Draw(image).ellipse((x, 240, x + 240, 550), fill="blue")
            image.save(work / f"{side}.png")
    prepare_scene(config, work, game, script, width, height, motion=bool(balance or spin or motion_case),
                  direct=spin, tone=spin)


def prepare_scene(config, work, game, script, width, height, *, motion, direct, tone, video=True, settings=None):
    shots = work / "frames"
    shots.mkdir()
    shutil.copyfile(Path(__file__).with_name(script), work / "installed.lua")
    shutil.copyfile(Path(__file__).with_name("capture.lua"), work / "capture.lua")
    profile = config / "basic/profiles/Act"
    scenes = config / "basic/scenes"
    profile.mkdir(parents=True)
    scenes.mkdir()
    (config / "global.ini").write_text("[General]\nLastVersion=553648131\nEnableAutoUpdates=false\n")
    (config / "user.ini").write_text(
        "[General]\nFirstRun=true\nLanguage=en-US\n[BasicWindow]\nSysTrayEnabled=false\n"
        "[Basic]\nProfile=Act\nProfileDir=Act\nSceneCollection=Probe\nSceneCollectionFile=Probe.json\n")
    (profile / "basic.ini").write_text(
        f"[General]\nName=Act\n[Video]\nBaseCX={width}\nBaseCY={height}\nOutputCX={width}\nOutputCY={height}\n"
        "[Output]\nMode=Simple\n[SimpleOutput]\nFilePath=" + shots.as_posix() + "\n", encoding="utf8")
    player = str(uuid.uuid4())
    scene = {
        "name": "Probe", "current_scene": "Stage", "current_program_scene": "Stage",
        "scene_order": [{"name": "Stage"}],
        "sources": [
            {"id": "image_source", "name": "Player", "uuid": player,
             "settings": {"file": (work / "left.png").as_posix()}},
            {"id": "broadcasteract", "name": "Game",
             "settings": {"package": game.as_posix(), "input": player}},
            {"id": "scene", "name": "Stage", "settings": {"id_counter": 2,
             "items": [{"name": "Player", "visible": False, "id": 1},
                       {"name": "Game", "visible": True, "id": 2}]}}],
        "modules": {"scripts-tool": [{"path": (work / "installed.lua").as_posix(), "settings": settings or {}}]}}
    stage = scene["sources"][-1]["settings"]
    game_settings = scene["sources"][1]["settings"]
    if not video:
        del game_settings["input"]
        del scene["sources"][0]
        del stage["items"][0]
    if motion:
        motion_id = str(uuid.uuid4())
        game_settings["input"] = player if direct else motion_id
        scene["sources"].insert(1, {"id": "scene", "name": "Motion", "uuid": motion_id,
                                    "settings": {"id_counter": 1, "items": [
                                        {"name": "Player", "visible": True, "id": 1}]}})
        scene["scene_order"].append({"name": "Motion"})
    if tone:
        # Loop a continuous stereo tone and gate it in Lua to preserve muted samples.
        tone = Path(__file__).resolve().with_name("tone.aac")
        sound = str(uuid.uuid4())
        sources = scene["sources"]
        game_settings["audioInput"] = sound
        stage["items"].append({"name": "Tone", "visible": True, "id": 3})
        stage["id_counter"] = 3
        sources.insert(1, {"id": "ffmpeg_source", "name": "Tone", "uuid": sound, "muted": True,
                           "settings": {"is_local_file": True, "local_file": tone.as_posix(), "looping": True,
                                        "restart_on_activate": False, "close_when_inactive": False}})
    (scenes / "Probe.json").write_text(json.dumps(scene), encoding="utf8")


EXIT_TIMEOUT = 20


def obs_log(config):
    return "".join(log.read_text(encoding="utf8", errors="replace")
                   for log in (config / "logs").glob("*.txt"))


def images(text, work, seen):
    # Consume only complete callback lines. OBS can report a path even if saving failed.
    paths = re.findall(r"\[Lua: installed\.lua\] ACT captured ([^\r\n]+)\r?\n", text)
    for name in paths[len(seen):]:
        path = Path(name).resolve()
        if path.parent != (work / "frames").resolve() or path.suffix.lower() != ".png" or path in seen:
            raise RuntimeError(f"Unexpected screenshot path: {path}")
        seen.add(path)
        with Image.open(path, formats=["PNG"]) as source:
            yield source.convert("RGB"), path


def frames(process, config, work, seen, *, natural_end=False, action_time=0):
    deadline = time.monotonic() + 90 + action_time
    while process.poll() is None and time.monotonic() < deadline:
        time.sleep(.1)
        text = obs_log(config)
        yield from images(text, work, seen)
        if "Cannot take new screenshot" in text:
            raise RuntimeError("OBS rejected screenshot request")
        if text:
            if not natural_end and text.count("Broadcasteract session status=0") > sum(
                    (work / mark).exists() for mark in ("first-stop", "stop")):
                raise RuntimeError("Game ended before the first successful dodge")
            if "Broadcasteract session status=3" in text:
                raise RuntimeError("Game execution failed")
            if "Broadcasteract session status=4" in text:
                raise RuntimeError("Game input is missing")
            if (work / "stop").exists() and "ACT installed stopped" in text:
                return
    raise RuntimeError(f"Installed game did not complete, {len(seen)} screenshots")


def score_mask(frame, box):
    return frame.crop(box).convert("L").point(lambda c: 255 if c > 190 else 0)


def has_ink(mask):
    # A solid 3x3 interior ignores isolated pixels and thin antialiasing fringes.
    return mask.filter(ImageFilter.MinFilter(3)).getbbox() is not None


def changed_score(initial, current):
    # A new numeral adds and removes strokes. A blank panel is not a score.
    return (has_ink(ImageChops.subtract(current, initial)) and
            has_ink(ImageChops.subtract(initial, current)))


def blue_bounds(frame, box):
    area = frame.crop(box)
    blue = ImageChops.subtract(area.getchannel("B"), area.getchannel("R"))
    return blue.point(lambda b: 255 if b > 195 else 0).filter(ImageFilter.MedianFilter(3)).getbbox()


def play(screenshots, work):
    initial, run = None, 1
    for frame, path in screenshots:
        if run == 2:
            mark = work / "restarted"
            if not mark.exists() or path.stat().st_mtime_ns <= mark.stat().st_mtime_ns:
                continue
        score = score_mask(frame, (319, 58, 445, 118))
        if initial is None:
            # Only move once the first beat is lit and we have the baseline.
            r, g, b = ImageStat.Stat(frame.crop((104, 158, 116, 164))).median
            if r > b and g > b and has_ink(score):
                initial = score
                (work / f"aim{run}").touch()
        elif not (work / "stop").exists():
            # The expanding wave can cross the HUD and the result area before impact.
            # CLEAR! has mint borders on both sides at every panel width (560..640).
            def border(left, right):
                return any(g > b > r and g > 200 for r, g, b in
                           frame.crop((left, 864, right, 867)).get_flattened_data())

            if (border(640, 720) and border(1200, 1280) and changed_score(initial, score)
                    and blue_bounds(frame, (1380, 360, 1460, 440))):
                print("ACT installed CLEAR and score changed", run, path.name)
                (work / ("first-stop" if run == 1 else "stop")).touch()
                if run == 1:
                    initial, run = None, 2
    if initial is None or not (work / "stop").exists():
        raise RuntimeError("Missing Dodge It! aim or successful dodge")


def play_balance(screenshots, work):
    # Compare the fixed sprite interiors, not OS-dependent text rasterization.
    def panel(frame, x, y, color):
        return all(max(abs(a - b) for a, b in zip(frame.getpixel((x + dx, y)), color)) < 18
                   for dx in (24, 325))

    step = 0
    for frame, path in screenshots:
        if step == 6:
            continue
        restarted = work / "restarted"
        if step == 5 and (not restarted.exists() or path.stat().st_mtime_ns < restarted.stat().st_mtime_ns):
            continue
        if step == 1:
            if not panel(frame, 465, 310, (23, 97, 100)):
                continue
        elif step == 4:
            if not panel(frame, 465, 177, (219, 73, 49)):
                continue
        else:
            # Wait for the first marker, otherwise head motion recalibrates the origin.
            if step == 2:
                marker = frame.crop((699, 90, 712, 193))
                if not any(r > 240 and 170 < g < 205 and b < 100 for r, g, b in marker.get_flattened_data()):
                    continue
            # Measure the silhouette relative to its initial span, not a single edge pixel.
            body = blue_bounds(frame, (400, 505, 880, 516))
            score = score_mask(frame, (325, 60, 393, 115))
            if not body or not has_ink(score):
                continue
            center = (body[0] + body[2]) / 2
            if step == 0:
                initial = score
                origin = center
                radius = (body[2] - body[0]) / 2
            elif step == 3:
                if center <= origin + radius / 2 or not changed_score(initial, score):
                    continue
            elif abs(center - origin) > radius / 2 or has_ink(ImageChops.difference(initial, score)):
                continue
        flag = ["hide", "restore", "aim", "spill", "result", "stop"][step]
        print("ACT installed Balance", flag, path.name)
        (work / flag).touch()
        step += 1
    if step != 6:
        raise RuntimeError("Missing Balance It! output")


def play_spin(screenshots, work):
    # Compare opaque sprite interiors so changing backgrounds don't affect the result.
    templates = {}
    for name, x, y, w, h in (("quiet", 640, 443, 560, 90), ("voice", 640, 443, 560, 90),
                              ("over", 640, 306, 640, 156),
                              ("dodge", 640, 125, 252, 52), ("ready", 640, 652, 270, 53)):
        with Image.open(ROOT / "samples/spin-it/images" / f"{name}.png") as src:
            img = src.convert("RGBA").resize((w, h))
            box = (x-w//2, y-h//2, x-w//2+w, y-h//2+h)
            templates[name] = img.convert("RGB"), img.getchannel("A").point(lambda a: 255 if a > 244 else 0), box

    def visible(name):
        sprite, mask, box = templates[name]
        diff = ImageChops.difference(frame.crop(box), sprite)
        return sum(ImageStat.Stat(diff, mask).mean) / 3 < 16

    def yellow(x, y):
        r, g, b = frame.getpixel((x, y))
        return r > 220 and g > 180 and b < 130

    def approaching():
        # The first monster is centered. Sample the four arcs of the shrinking
        # warning ring along its diagonals, across the full range of diameters.
        return any(all(yellow(640 + dx * d, 360 + dy * d)
                       for dx in (-1, 1) for dy in (-1, 1))
                   for d in range(36, 98))

    run, phase = 1, "quiet"
    for frame, path in screenshots:
        cam = frame.crop((912, 505, 1248, 694))
        blue = ImageChops.subtract(cam.getchannel("B"), cam.getchannel("R"))
        bounds = blue.point(lambda b: 255 if b > 195 else 0).getbbox()
        if not bounds:
            continue
        score = score_mask(frame, (102, 26, 240, 80))
        before = phase
        if phase == "quiet" and visible("quiet") and has_ink(score):
            expected = (141, 32, 195, 109) if run == 1 else (169, 47, 209, 105)
            if any(abs(a-b) > 3 for a, b in zip(bounds, expected)):
                raise RuntimeError(f"Unexpected camera placement: {bounds}, expected {expected}")
            if run == 1:
                zero = score
            else:
                if not (work / "natural").exists():
                    raise RuntimeError("Restart without natural stop")
                if has_ink(ImageChops.difference(zero, score)):
                    raise RuntimeError("Score not reset on restart")
                origin = bounds
            phase = "voice"
        elif phase == "voice" and visible("voice"):
            (work / f"voice{run}").touch()
            phase = "launch"
        elif phase == "launch" and not visible("voice") and visible("ready"):
            (work / f"fly{run}").touch()
            phase = "enemy" if run == 1 else "wall"
        elif phase == "enemy" and approaching():
            (work / f"attack{run}").touch()
            phase = "score"
        elif phase == "score" and changed_score(zero, score):
            (work / f"hit{run}").touch()
            phase = "collision"
        elif phase == "collision" and visible("over"):
            run, phase = 3, "quiet"
        elif phase in ("wall", "evasion") and visible("dodge"):
            pointer = [x for x in range(440, 840) if yellow(x, 591)]
            stripe = [x for x in range(440, 840) if yellow(x, 578)]
            if not pointer or not stripe:
                continue
            if phase == "wall" and min(pointer) > max(stripe):
                (work / "steer").touch()
                phase = "evasion"
            elif phase == "evasion" and bounds[2] < origin[0] and max(pointer) < min(stripe):
                phase = "passage"
        elif phase == "passage" and not visible("dodge") and visible("ready"):
            (work / "stop").touch()
            phase = "passed"
        if phase != before:
            print("ACT installed Spin", before, path.name)
        elif visible("over") and phase != "quiet":
            raise RuntimeError(f"Unexpected collision during {phase}")
    if phase != "passed" or not (work / "manual").exists():
        raise RuntimeError(f"Missing Spin It! output: {phase}")


def finish(process, config, work, seen):
    try:
        (work / "shutdown").touch()
        deadline = time.monotonic() + EXIT_TIMEOUT
        while True:
            text = obs_log(config)
            stopped = "ACT installed stopped" in text
            drained = "ACT capture drained" in text
            if stopped and drained:
                # A failed assertion may have interrupted the consumer mid-capture.
                for _ in images(text, work, seen):
                    pass
                if len(seen) != text.count("[Lua: installed.lua] ACT capture requested"):
                    raise RuntimeError("Missing screenshot path or request")
                break
            if process.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError(f"Incomplete shutdown: stopped={stopped}, drained={drained}")
            time.sleep(.1)
    finally:
        if process.poll() is None:
            try:
                subprocess.run(["pwsh", "-NoProfile", "-Command",
                                f"(Get-Process -Id {process.pid}).CloseMainWindow()"], timeout=EXIT_TIMEOUT)
                process.wait(timeout=EXIT_TIMEOUT)
            except (OSError, subprocess.TimeoutExpired):
                process.kill()
                process.wait()
                raise
        print(f"OBS exit code {process.returncode}")
        if process.returncode:
            raise RuntimeError(f"OBS exit code {process.returncode}")


def check(exe, config, work, game, args=(), *, motion_case=None):
    if config.exists():
        raise RuntimeError("Refusing to modify an existing OBS profile")
    if work.exists() and any(work.iterdir()):
        raise RuntimeError("Refusing to reuse an OBS test directory")
    balance = game.name == "Balance-It.bactgame"
    spin = game.name == "Spin-It.bactgame"
    prepare(config, work, game, balance, spin, motion_case)
    run_obs(exe, config, work, args, play_spin if spin else play_balance if balance else play,
            natural_end=spin or balance)


def run_obs(exe, config, work, args, scenario, *, natural_end, action_time=0, env=None):
    process = subprocess.Popen([exe, "--disable-updater", "--disable-shutdown-check", *args],
                               cwd=exe.parent, env=env, creationflags=subprocess.CREATE_NO_WINDOW)
    seen = set()
    try:
        try:
            screenshots = frames(process, config, work, seen, natural_end=natural_end, action_time=action_time)
            scenario(screenshots, work)
        finally:
            finish(process, config, work, seen)
    finally:
        for log in (config / "logs").glob("*.txt"):
            for line in log.read_text(encoding="utf8", errors="replace").splitlines():
                if any(word in line.lower() for word in ("broadcasteract", "act installed", "act local", "act capture", "cannot take", "failed", "error", "leaks",
                                                         "adapter", "fps:", "base resolution", "windows version:", "running as administrator:", "services.json")):
                    print(line)


if __name__ == "__main__":
    if os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
        raise SystemExit("Run only on a GitHub-hosted VM")
    sys.stdout.reconfigure(encoding="utf-8")
    case = sys.argv[1]
    motion = case if case in MOTION_CASES else None
    game = "dodge" if motion else case
    check(Path(os.environ["ProgramFiles"]) / "obs-studio/bin/64bit/obs64.exe",
          Path(os.environ["APPDATA"]) / "obs-studio", ROOT / ".tmp/installed",
          ROOT / ".tmp/dist" / {"spin": "Spin-It.bactgame", "balance": "Balance-It.bactgame", "dodge": "Dodge-It.bactgame"}[game],
          motion_case=motion)
