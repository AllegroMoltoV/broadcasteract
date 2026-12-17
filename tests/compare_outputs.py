# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare two remuxes of the same OBS output, with the 220 Hz test track."""
import argparse
import array
import json
import math
import statistics
import subprocess
from pathlib import Path


def packets(path, stream):
    data = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", stream, "-show_packets",
        "-show_entries", "packet=pts_time,data_hash", "-show_data_hash", "sha256",
        "-of", "json", str(path),
    ])
    return [(float(p["pts_time"]), p["data_hash"]) for p in json.loads(data)["packets"]]


def compare(live, recording):
    offsets = []
    for stream in ("v:0", "a:0"):
        received = packets(live, stream)
        recorded = packets(recording, stream)
        if not received or len(received) != len(recorded):
            raise ValueError(f"{stream}: {len(received)} received vs {len(recorded)} recorded")
        for i, ((t1, h1), (t2, h2)) in enumerate(zip(received, recorded)):
            if h1 != h2:
                raise ValueError(f"{stream}: different payload at packet {i}")
            offsets.append(t1 - t2)
        print(stream, len(received), "matching packets")
    # FLV and MKV can round timestamps independently to whole milliseconds.
    spread = round(1000 * (max(offsets) - min(offsets)), 6)
    print("Relative timestamp spread (ms):", spread)
    if spread > 2:
        raise ValueError("Timestamp drift exceeds millisecond rounding in two containers")


def amplitudes(samples, frequency):
    # Goertzel at one frequency per 50 ms window, 10 cycles or more for the bed.
    weight = 2 * math.cos(math.tau * frequency / 8000)
    for i in range(0, len(samples) - 399, 400):
        a = b = 0.0
        for sample in samples[i:i + 400]:
            a, b = sample + weight * a - b, a
        yield math.sqrt(a*a + b*b - weight*a*b) / 200


def inspect(path):
    samples = array.array("h", subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path), "-ar", "8000",
        "-ac", "1", "-f", "s16le", "-",
    ]))
    bed = list(amplitudes(samples, 220))[2:-2]
    print("220 Hz min/median/max:", round(min(bed)), round(statistics.median(bed)), round(max(bed)))
    # Test fixture only. Report onsets for inspection, without imposing a product limit.
    for hz in (880, 659, 988, 1318, 392, 311, 196):
        levels = list(amplitudes(samples, hz))
        times = [i/20 for i, value in enumerate(levels)
                 if value > 1200 and (not i or levels[i-1] <= 1200)]
        if times:
            print(hz, "Hz", len(times), "onsets (s from decoded audio start):", times)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("live", type=Path)
    parser.add_argument("recording", type=Path)
    args = parser.parse_args()
    compare(args.live, args.recording)
    inspect(args.recording)
