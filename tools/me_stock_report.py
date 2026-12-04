#!/usr/bin/env python3
"""Analyze the SDK's existing rex_profile.log windows; no game assets needed."""
import argparse
import json
import math
import re
from pathlib import Path

HEADER = re.compile(r"^==== (\d+(?:\.\d+)?) s \| mode: ([^|]+) \| game (\d+(?:\.\d+)?) fps \| CPU total (\d+(?:\.\d+)?)%", re.M)
CLOCK = re.compile(r"clocks: CPU (\d+(?:\.\d+)?) MHz, GPU (\d+(?:\.\d+)?) MHz, memory (\d+(?:\.\d+)?) MHz")
AUDIO = re.compile(r"audio: \d+ client blocks mixed, (\d+) requests without data")

def parse(text):
    matches = list(HEADER.finditer(text))
    windows = []
    for i, match in enumerate(matches):
        seconds, mode, fps, cpu = match.groups()
        block = text[match.end():matches[i+1].start() if i+1 < len(matches) else len(text)]
        clock = CLOCK.search(block)
        audio = AUDIO.search(block)
        windows.append(dict(seconds=float(seconds), mode=mode.strip(), fps=float(fps),
                            cpu_percent=float(cpu),
                            clocks_mhz=[float(x) for x in clock.groups()] if clock else None,
                            audio_requests_without_data=int(audio[1]) if audio else None))
    return windows

def summarize(windows, expected, skip, limit=None, tolerance=0.2, min_seconds=60.0):
    # Startup is never gameplay. Keep other modes visible as invalid evidence.
    normal = [w for w in windows if w["mode"] != "startup"]
    selected = normal[skip:None if limit is None else skip+limit]
    def valid(w):
        return (w["mode"] == "normal" and w["seconds"] >= 8 and
                w["clocks_mhz"] is not None and all(abs(a-b) <= tolerance
                for a,b in zip(w["clocks_mhz"], expected)) and
                w["audio_requests_without_data"] is not None)
    good = [w for w in selected if valid(w)]
    seconds = sum(w["seconds"] for w in good)
    fps = sum(w["fps"]*w["seconds"] for w in good)/seconds if seconds else None
    under = sum(w["seconds"] for w in good if w["fps"] < 29.5)
    enough = seconds >= min_seconds and (limit is None or len(selected) == limit)
    complete = bool(selected) and len(good) == len(selected)
    return dict(selected_windows=len(selected), valid_windows=len(good), invalid_windows=len(selected)-len(good),
                expected_mhz=expected, tolerance_mhz=tolerance, valid_seconds=round(seconds,2),
                weighted_fps=round(fps,3) if fps is not None else None,
                worst_window_fps=min((w["fps"] for w in good), default=None),
                seconds_below_29_5_fps=round(under,2),
                audio_requests_without_data=sum(w["audio_requests_without_data"] for w in good),
                window_screen_pass=bool(complete and enough and fps is not None and fps >= 29.9 and under == 0),
                windows=selected,
                caveat="Clock readbacks are point samples; window FPS is not per-frame pacing. Gameplay selection and visual/audio checks are manual.")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("log", type=Path)
    p.add_argument("--clocks", nargs=3, type=float, required=True, metavar=("CPU","GPU","RAM"))
    p.add_argument("--skip", type=int, required=True, help="non-startup windows to skip before gameplay")
    p.add_argument("--windows", type=int, required=True, help="number of consecutive gameplay windows")
    p.add_argument("--min-seconds", type=float, default=60)
    p.add_argument("--tolerance", type=float, default=0.2)
    p.add_argument("--require-pass", action="store_true")
    a = p.parse_args()
    if (a.skip < 0 or a.windows <= 0 or any(not math.isfinite(x) or x <= 0 for x in a.clocks)
            or not math.isfinite(a.min_seconds) or a.min_seconds <= 0
            or not math.isfinite(a.tolerance) or a.tolerance < 0):
        p.error("invalid window, clock, or threshold arguments")
    result = summarize(parse(a.log.read_text(encoding="utf-8", errors="replace")), a.clocks,
                       a.skip, a.windows, a.tolerance, a.min_seconds)
    print(json.dumps(result, indent=2, allow_nan=False))
    return 1 if a.require_pass and not result["window_screen_pass"] else 0

if __name__ == "__main__":
    raise SystemExit(main())
