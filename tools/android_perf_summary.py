#!/usr/bin/env python3
"""Summarise an Android sonic4 log: frame rate, pacer steps, audio silence and gaps, presenter, hints.

Usage: python3 tools/android_perf_summary.py sonic4.log [more.log ...]

Reads the lines the game already writes ([fps], [s4 speed], [s4 frame], [s4 hint], [audio], [presenter]). Prints one
block per log. The numbers are the ones docs/progress-log.md (2026-12-02, late) names as the checks for each change.
"""
import re
import statistics
import sys


def nums(pattern, text):
    return [float(x) for x in re.findall(pattern, text)]


def summarise(path):
    text = open(path, encoding="utf-8", errors="replace").read()
    out = [f"== {path}"]

    swaps = nums(r"guest swaps: ([0-9.]+) per second", text)
    if swaps:
        out.append(f"guest swaps/s: mean {statistics.mean(swaps):.1f}, median {statistics.median(swaps):.1f}, "
                   f"min {min(swaps):.1f}, max {max(swaps):.1f} ({len(swaps)} windows of 5 s)")

    steps = nums(r"pacer steps ([0-9]+)", text)
    if steps:
        out.append(f"pacer steps per 10 s: mean {statistics.mean(steps):.0f} (600 = full speed)")
    if swaps and steps:
        out.append(f"pacer steps per swap: {statistics.mean(steps) / 10 / statistics.mean(swaps):.2f} (about 1.0 is the goal)")

    held = re.findall(r"Presents that woke the frame thread (\d+), held back (\d+)", text)
    if held:
        woke = sum(int(w) for w, _ in held)
        skip = sum(int(h) for _, h in held)
        out.append(f"presents: woke the frame thread {woke}, held back {skip}"
                   + ("  (0 both: the Present hold is not running)" if woke == 0 and skip == 0 else ""))

    work = nums(r"guest work mean ([0-9.]+)", text)
    wait = nums(r"pacer wait mean ([0-9.]+)", text)
    if work:
        out.append(f"guest work per frame: mean {statistics.mean(work):.2f} ms; pacer wait mean "
                   f"{statistics.mean(wait) if wait else 0:.2f} ms")
    over = nums(r"over 33 ms ([0-9]+)", text)
    if over:
        out.append(f"frames over 33 ms: {int(sum(over))}")

    silence = re.findall(r"([0-9]+) frames with data and ([0-9]+) of silence", text)
    if silence:
        data = sum(int(d) for d, _ in silence)
        quiet = sum(int(s) for _, s in silence)
        out.append(f"audio silence: {100.0 * quiet / (data + quiet):.1f} percent ({quiet} of {data + quiet} frames)")
    gaps = nums(r"longest gap between callbacks ([0-9.]+)", text)
    if gaps:
        out.append(f"device callback gap: longest {max(gaps):.1f} ms; windows at 60 ms or more: "
                   f"{sum(1 for g in gaps if g >= 60)}")
    queue = re.findall(r"game queue (\d+)-(\d+) frames", text)
    if queue:
        out.append(f"game queue minimum seen: {min(int(a) for a, _ in queue)} (1 or more is the goal)")

    for tag in ("nice -16", "setpriority(-16) refused"):
        if tag in text:
            out.append(f"audio priority: '{tag}' line present")
    if "[s4 hint] session created" in text:
        out.append("performance hint: session created")
    elif "no Performance Hint API" in text or "no performance hint manager" in text:
        out.append("performance hint: not available on this system")

    created = len(re.findall(r"Creating graphics pipeline state", text))
    out.append(f"pipelines created: {created}")
    if "[thermal]" not in text:
        out.append("thermal: no [thermal] lines in this log")
    return "\n".join(out)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    print("\n\n".join(summarise(p) for p in sys.argv[1:]))
