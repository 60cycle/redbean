#!/usr/bin/env python3
"""Compare builds of sim/podxt_bench: run them in turn, several rounds, and print what changed.

    tools/bench_ab.py [--rounds 3] [--reps 5] [--seconds 4] [--cpu 7] base=path/to/bench_a new=path/to/bench_b ...

Each run is `podxt_bench bench <reps> <seconds> alone csv`, pinned to one CPU. The cycle counts are of the undisturbed
run (podxt_bench takes each block of 16 frames at its fastest over the repetitions); the lowest over the rounds is
kept, and the range over the rounds shows how much a number can be trusted. The first build is the reference. The
audio hashes of all builds must be the same: the emulation is exact or the comparison means nothing.
"""
import os
import subprocess
import sys

rounds, reps, seconds, cpu = 3, 5, 4, 7
builds = []
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == "--rounds": rounds = int(args.pop(0))
    elif a == "--reps": reps = int(args.pop(0))
    elif a == "--seconds": seconds = float(args.pop(0))
    elif a == "--cpu": cpu = int(args.pop(0))
    elif "=" in a: builds.append(a.split("=", 1))
    else: sys.exit(__doc__)
if len(builds) < 2:
    sys.exit(__doc__)

sim = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sim")
runs = {name: [] for name, _ in builds}  # name -> list of {preset: fields}
for r in range(rounds):
    order = builds if r % 2 == 0 else builds[::-1]  # so that no build always runs first
    for name, path in order:
        out = subprocess.run(["taskset", "-c", str(cpu), os.path.abspath(path), "bench", str(reps), str(seconds), "alone", "csv"],
                             cwd=sim, capture_output=True, text=True, check=True).stdout
        rows = {}
        for line in out.splitlines():
            f = line.split(",")
            if f[0] == "csv":
                rows[f[1]] = f[2:]
        runs[name].append(rows)
        print(f"round {r + 1} {name}: {float(rows['all'][1]):.0f} cycles/frame", file=sys.stderr, flush=True)

ref = builds[0][0]
# the rows that every build has (an older podxt_bench has no "save")
presets = [p for p in runs[ref][0] if all(p in run for name, _ in builds for run in runs[name])]


def stat(name, preset, col):
    v = [float(run[preset][col]) for run in runs[name]]
    return min(v), max(v)


ok = True
for name, _ in builds:
    for p in presets:
        if p == "all":
            continue
        hashes = {run[p][7] for run in runs[name]} | {run[p][7] for run in runs[ref]}
        if len(hashes) != 1 or any(run[p][8] != "1" for run in runs[name]):
            ok = False
            print(f"AUDIO DIFFERS: {name} {p} {sorted(hashes)}")

# columns of the csv after the name: 0 ins, 1 cycles, 2 ns, 3 median ns, 4 worst16 ns, 5 worst64 ns, 6 worst64 cycles,
# 7 audio hash, 8 the same every time, 9 worst512 cycles (not from an older podxt_bench)
print(f"{rounds} rounds of {reps} x {seconds:g} s, cpu {cpu}. Lowest over the rounds (range over the rounds), change against {ref}")
for title, col, unit, scale in (("instructions per frame", 0, "", 1), ("cycles per frame", 1, "", 1), ("ns per frame", 2, "", 1),
                                ("dearest 64 frames, cycles", 6, "", 1), ("dearest 512 frames, cycles", 9, "", 1),
                                ("dearest 64 frames, us", 5, "", 1e-3)):
    if any(len(run[p]) <= col for name, _ in builds for run in runs[name] for p in presets if p != "all"):
        continue
    print(f"\n{title}")
    print(f"{'':8}" + "".join(f"{name:>30}" for name, _ in builds))
    for p in presets:
        if p == "all" and col > 2:
            continue
        line = f"{p:8}"
        lo0, _ = stat(ref, p, col)
        for name, _ in builds:
            lo, hi = stat(name, p, col)
            spread = 100 * (hi - lo) / lo
            delta = "" if name == ref else f" {100 * (lo - lo0) / lo0:+6.2f}%"
            line += f"{lo * scale:12.1f} ({spread:4.1f}%){delta:>9}"
        print(line)
sys.exit(0 if ok else 1)
