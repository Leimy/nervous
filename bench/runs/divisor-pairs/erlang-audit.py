#!/usr/bin/env python3
"""Check native Erlang JIT prime results and report single-scheduler medians."""
import argparse
from pathlib import Path
import re
from statistics import median

EXPECTED = {250_000: 22_044, 1_000_000: 78_498}


def check(path):
    lines = path.read_text().splitlines()
    if len(lines) != 27 or not re.fullmatch(r"OTP [0-9]+ jit aarch64-apple-darwin[0-9.]+ schedulers 1", lines[0]):
        raise ValueError("expected native arm64 Mac JIT, one scheduler, one warmup and 12 rounds per size")
    print(lines[0])
    samples = {n: [] for n in EXPECTED}
    rows = iter(lines[1:])
    for rnd in range(13):
        sizes = tuple(EXPECTED)
        if rnd % 2:
            sizes = sizes[::-1]
        for n in sizes:
            row = next(rows)
            actual_round, size, ns, answer = map(int, row.split())
            if (actual_round, size, answer) != (rnd, n, EXPECTED[n]) or ns <= 0:
                raise ValueError(f"incorrect prime-count trial {row!r}")
            if rnd:
                samples[n].append(ns/1e6)
    for n, times in samples.items():
        print(f"N={n} answer {EXPECTED[n]} median {median(times):.3f} ms "
              f"(range {min(times):.3f}..{max(times):.3f}, {len(times)} timed observations)")
    print("validated 26 trials including warmups")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trials", type=Path)
    check(parser.parse_args().trials)
