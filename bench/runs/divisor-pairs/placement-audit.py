#!/usr/bin/env python3
"""Audit the six balanced three-executor orders, excluding warmups from timings."""
import argparse
from pathlib import Path
from statistics import median

# Expected result, reductions and collections for each frozen module.
WORK = {
    "prime250": ("22044", 73_238_495, 0),
    "ring": ("200000", 4_020_288, 24_442),
    "prime1m": ("78498", 496_964_366, 0),
    "hill": ("${126, 63}", 10_986_852, 563),
}
ORDERS = (("stock", "candidate", "separate"), ("candidate", "separate", "stock"),
          ("separate", "stock", "candidate"), ("separate", "candidate", "stock"),
          ("candidate", "stock", "separate"), ("stock", "separate", "candidate"))


def plan():
    for rnd in range(13):
        order = ORDERS[max(rnd - 1, 0) % len(ORDERS)]
        jobs = tuple(WORK)
        if rnd and rnd % 2 == 0:
            jobs = jobs[::-1]
        for job in jobs:
            for arm in order:
                yield rnd, job, arm


def check(path):
    keys = list(plan())
    lines = path.read_text().splitlines()
    if len(lines) != len(keys):
        raise ValueError(f"wanted {len(keys)} trials, found {len(lines)}")
    times = {}
    for key, line in zip(keys, lines):
        rnd, job, arm, ns, dispatch, red, gc, failures, answer = line.split(maxsplit=8)
        if (int(rnd), job, arm) != key:
            raise ValueError(f"unexpected order at {line!r}, wanted {key}")
        ns, dispatch, red, gc, failures = map(int, (ns, dispatch, red, gc, failures))
        if (min(ns, dispatch) <= 0 or failures != 0 or
                (answer, red, gc) != WORK[job]):
            raise ValueError(f"unexpected timing, work, or result in {line!r}")
        times[key] = ns / 1e6
    for job, (answer, reductions, collections) in WORK.items():
        print(f"{job}: result {answer}, reductions {reductions}, collections {collections}")
        for left, right in (("stock", "candidate"), ("stock", "separate"), ("candidate", "separate")):
            base = [times[r, job, left] for r in range(1, 13)]
            comp = [times[r, job, right] for r in range(1, 13)]
            delta = [100 * (b/a - 1) for a, b in zip(base, comp)]
            print(f"  {left} -> {right}: {median(base):.3f} -> {median(comp):.3f} ms, "
                  f"median paired {median(delta):+.2f}% ({min(delta):+.2f}..{max(delta):+.2f}), "
                  f"faster {sum(x < 0 for x in delta)}/12")
    print(f"validated {len(keys)} trials including warmups")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trials", type=Path)
    check(parser.parse_args().trials)
