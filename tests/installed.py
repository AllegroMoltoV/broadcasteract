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


def prepare(config, work, game):
    shots = work / "frames"
    shots.mkdir(parents=True)
    shutil.copyfile(Path(__file__).with_suffix(".lua"), work / "installed.lua")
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
        "[General]\nName=Act\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\n"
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
    (scenes / "Probe.json").write_text(json.dumps(scene), encoding="utf8")


def play(process, config, work):
    seen = set()
    initial = None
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
        for log in (config / "logs").glob("*.txt"):
            text = log.read_text(encoding="utf8", errors="replace")
            if "Broadcasteract session status=0" in text and not (work / "stop").exists():
                raise RuntimeError("Game ended before the first successful dodge")
            if "Broadcasteract session status=4" in text:
                raise RuntimeError("Game input is missing")
            if (work / "stop").exists() and "ACT installed stopped" in text:
                return
    raise RuntimeError(f"Installed game did not complete, {len(seen)} screenshots")


def check(exe, config, work, game, args=()):
    if config.exists():
        raise RuntimeError("Refusing to modify an existing OBS profile")
    prepare(config, work, game)
    process = subprocess.Popen([exe, "--disable-updater", "--disable-shutdown-check", *args],
                               cwd=exe.parent, creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        play(process, config, work)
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
                                                         "windows version:", "running as administrator:", "services.json")):
                    print(line)
    if process.returncode:
        raise RuntimeError(f"OBS exit code {process.returncode}")


if __name__ == "__main__":
    if os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted":
        raise SystemExit("Run only on a GitHub-hosted VM")
    sys.stdout.reconfigure(encoding="utf-8")
    check(Path(os.environ["ProgramFiles"]) / "obs-studio/bin/64bit/obs64.exe",
          Path(os.environ["APPDATA"]) / "obs-studio", ROOT / ".tmp/installed",
          ROOT / ".tmp/dist/Dodge-It.zip")
