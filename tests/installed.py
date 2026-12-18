# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the packaged plugin in a fresh OBS profile using the actual rendered frames."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import uuid

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]


def prepare(config, work, game, balance):
    shots = work / "frames"
    shots.mkdir(parents=True)
    shutil.copyfile(Path(__file__).with_name("balance.lua" if balance else "installed.lua"), work / "installed.lua")
    width, height = (1280, 720) if balance else (1920, 1080)
    if balance:
        image = Image.new("RGBA", (width, height))
        ImageDraw.Draw(image).ellipse((537, 120, 743, 413), fill="blue")
        image.save(work / "left.png")
    else:
        for side, x in (("left", 400), ("right", 1300)):
            image = Image.new("RGBA", (1920, 1080))
            ImageDraw.Draw(image).ellipse((x, 240, x + 240, 550), fill="blue")
            image.save(work / f"{side}.png")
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
        "modules": {"scripts-tool": [{"path": (work / "installed.lua").as_posix(), "settings": {}}]}}
    if balance:
        motion = str(uuid.uuid4())
        scene["sources"][1]["settings"]["input"] = motion
        scene["sources"].insert(1, {"id": "scene", "name": "Motion", "uuid": motion,
                                    "settings": {"id_counter": 1, "items": [
                                        {"name": "Player", "visible": True, "id": 1}]}})
        scene["scene_order"].append({"name": "Motion"})
    (scenes / "Probe.json").write_text(json.dumps(scene), encoding="utf8")


def frames(process, config, work, *, natural_end=False):
    seen = set()
    deadline = time.monotonic() + 90
    while process.poll() is None and time.monotonic() < deadline:
        time.sleep(.1)
        for path in sorted((work / "frames").glob("*.png"), key=lambda p: p.stat().st_mtime_ns):
            if path in seen:
                continue
            try:
                with Image.open(path) as source:
                    frame = source.convert("RGB")
            except OSError:  # OBS writes PNGs asynchronously.
                continue
            seen.add(path)
            yield frame, path
        for log in (config / "logs").glob("*.txt"):
            text = log.read_text(encoding="utf8", errors="replace")
            if not natural_end and "Broadcasteract session status=0" in text and not (work / "stop").exists():
                raise RuntimeError("Game ended before the first successful dodge")
            if "Broadcasteract session status=3" in text:
                raise RuntimeError("Game execution failed")
            if "Broadcasteract session status=4" in text:
                raise RuntimeError("Game input is missing")
            if (work / "stop").exists() and "ACT installed stopped" in text:
                return
    raise RuntimeError(f"Installed game did not complete, {len(seen)} screenshots")


def play(process, config, work):
    initial = None
    for frame, path in frames(process, config, work):
        score = frame.crop((319, 58, 445, 118))
        if initial is None:
            # The first yellow beat lights up once a target has been acquired.
            r, g, b = frame.getpixel((110, 161))
            if r > b and g > b:
                initial = score
        elif not (work / "stop").exists():
            # Only CLEAR! has mint letters in the result panel.
            colors = frame.crop((740, 810, 1180, 920)).getcolors(440 * 110)
            mint = sum(count for count, (r, g, b) in colors if g > b > r and g > 200)
            if mint and score.tobytes() != initial.tobytes() and frame.getpixel((1420, 400))[2] > 200:
                print("ACT installed CLEAR and score changed", path.name)
                (work / "stop").touch()


def play_balance(process, config, work):
    # Compare the fixed sprite interiors, not OS-dependent text rasterization.
    def panel(frame, x, y, color):
        return all(max(abs(a - b) for a, b in zip(frame.getpixel((x + dx, y)), color)) < 18
                   for dx in (24, 325))

    step = 0
    for frame, path in frames(process, config, work, natural_end=True):
        if step == 6 or (step == 5 and not (work / "restarted").exists()):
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
            # At y=510 the centered silhouette ends near x=696; x=710 requires a rightward move.
            x = 710 if step == 3 else 640
            r, g, b = frame.getpixel((x, 510))
            if r > 40 or g > 40 or b < 220:
                continue
            score = frame.crop((325, 60, 393, 115)).convert("L").point(lambda c: 255 if c > 190 else 0)
            if not score.getbbox():
                continue
            if step == 0:
                initial = score.tobytes()
            elif step == 3:
                if score.tobytes() == initial:
                    continue
            elif score.tobytes() != initial:
                continue
        flag = ["hide", "restore", "aim", "spill", "result", "stop"][step]
        print("ACT installed Balance", flag, path.name)
        (work / flag).touch()
        step += 1
    if step != 6:
        raise RuntimeError("Missing Balance It! output")


def check(exe, config, work, game, args=()):
    if config.exists():
        raise RuntimeError("Refusing to modify an existing OBS profile")
    balance = game.name == "Balance-It.zip"
    prepare(config, work, game, balance)
    process = subprocess.Popen([exe, "--disable-updater", "--disable-shutdown-check", *args],
                               cwd=exe.parent, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        (play_balance if balance else play)(process, config, work)
    finally:
        if process.poll() is None:
            subprocess.run(["pwsh", "-NoProfile", "-Command",
                            f"(Get-Process -Id {process.pid}).CloseMainWindow()"])
            try:
                process.wait(timeout=20)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        for log in (config / "logs").glob("*.txt"):
            for line in log.read_text(encoding="utf8", errors="replace").splitlines():
                if any(word in line.lower() for word in ("broadcasteract", "act installed", "failed", "error", "leaks",
                                                         "adapter", "fps:", "base resolution", "windows version:", "running as administrator:", "services.json")):
                    print(line)
    if process.returncode:
        raise RuntimeError(f"OBS exit code {process.returncode}")


if __name__ == "__main__":
    if os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
        raise SystemExit("Run only on a GitHub-hosted VM")
    sys.stdout.reconfigure(encoding="utf-8")
    check(Path(os.environ["ProgramFiles"]) / "obs-studio/bin/64bit/obs64.exe",
          Path(os.environ["APPDATA"]) / "obs-studio", ROOT / ".tmp/installed",
          ROOT / ".tmp/dist" / {"balance": "Balance-It.zip", "dodge": "Dodge-It.zip"}[sys.argv[1]])
