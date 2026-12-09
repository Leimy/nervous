#!/usr/bin/env python3
"""Check every recorded answer and work count; summarize within-round paired times."""
import argparse
from pathlib import Path
from statistics import median

# The prime accounting is derived separately in work-oracle.py. The prior
# native record fixes Hill and ring; the stock warmup also checks all arms.
WORK = {
    "prime250": ("22044", 73238495, 0),
    "prime1m": ("78498", 496964366, 0),
    "parity": ("124999", None, 0),
    "square": ("4995000", None, 0),
    "hill": ("${126, 63}", 10986852, 563),
    "ring": ("200000", 4020288, 24442),
}
FULL = ("prime250", "hill", "prime1m", "parity", "square", "ring")
PILOT = ("stock", "charge", "parityskip", "both")
WILLIAMS = ((0, 1, 3, 2), (1, 2, 0, 3), (2, 3, 1, 0), (3, 0, 2, 1))


def keys(pilot):
    if pilot:
        for rnd in range(9):
            workloads = ("prime250", "prime1m")
            if rnd in (2, 4, 5, 7):
                workloads = workloads[::-1]
            order = WILLIAMS[max(0, rnd - 1) % 4]
            for w in workloads:
                for i in order:
                    yield rnd, w, PILOT[i]
    else:
        for rnd in range(13):
            k = max(0, rnd - 1) % 6
            order = ("stock", "candidate")
            if rnd in (2, 4, 6, 7, 9, 11):
                order = order[::-1]
            for w in FULL[k:] + FULL[:k]:
                for a in order:
                    yield rnd, w, a


def check(filename, pilot):
    planned = list(keys(pilot))
    lines = filename.read_text().splitlines()
    if len(lines) != len(planned):
        raise ValueError(f"expected {len(planned)} rows, found {len(lines)}")
    times, basework = {}, {}
    for line, key in zip(lines, planned):
        rnd, w, a, ns, dispatch, red, gc, failed, answer = line.split(maxsplit=8)
        if (int(rnd), w, a) != key:
            raise ValueError(f"unexpected trial {line!r}, wanted {key}")
        ns, dispatch, red, gc, failed = map(int, (ns, dispatch, red, gc, failed))
        expected_answer, expected_red, expected_gc = WORK[w]
        if int(rnd) == 0 and a == "stock":
            basework[w] = red
        if (min(ns, dispatch, red) <= 0 or answer != expected_answer or
                red != basework[w] or (expected_red is not None and red != expected_red) or
                gc != expected_gc or failed != 0):
            raise ValueError(f"incorrect work or result: {line}")
        times[key] = ns / 1e6

    n = 8 if pilot else 12
    arms = PILOT[1:] if pilot else ("candidate",)
    for w in ("prime250", "prime1m") if pilot else FULL:
        print(f"{w}: result {WORK[w][0]}, reductions {basework[w]}, collections {WORK[w][2]}")
        def compare(a, b):
            left = [times[r, w, a] for r in range(1, n + 1)]
            right = [times[r, w, b] for r in range(1, n + 1)]
            diffs = [100 * (y / x - 1) for x, y in zip(left, right)]
            print(f"  {a} -> {b}: {median(left):.3f} -> {median(right):.3f} ms, "
                  f"median paired {median(diffs):+.2f}% ({min(diffs):+.2f}..{max(diffs):+.2f}), "
                  f"faster {sum(d < 0 for d in diffs)}/{n}")
        for a in arms:
            compare("stock", a)
        if pilot:
            compare("charge", "both")
            compare("parityskip", "both")
    print(f"validated {len(lines)} trials including warmups")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pilot", action="store_true")
    parser.add_argument("trials", type=Path)
    args = parser.parse_args()
    check(args.trials, args.pilot)
