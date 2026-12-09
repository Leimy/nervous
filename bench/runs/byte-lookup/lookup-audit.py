#!/usr/bin/env python3
"""Audit one or both four-arm series and report median paired changes."""
from pathlib import Path
from statistics import median
import sys

ARMS = ("stock", "old", "guard", "new")
ANSWERS = {"prepared": "1242", "forest": "1242", "hill": "${126, 63}"}
ORDERS = (
    ("stock", "old", "new", "guard"),
    ("old", "guard", "stock", "new"),
    ("guard", "new", "old", "stock"),
    ("new", "stock", "guard", "old"),
)
JOBS = (
    ("prepared", "forest", "hill"),
    ("forest", "hill", "prepared"),
    ("hill", "prepared", "forest"),
)


def validate(path):
    series = None
    rows = {}
    counters = {}
    sequence = []
    for line in Path(path).read_text().splitlines():
        s, rnd, job, arm, ns, dispatch, reductions, gc, answer = line.split(maxsplit=8)
        s, rnd, ns, dispatch, reductions, gc = map(int, (s, rnd, ns, dispatch, reductions, gc))
        if series is None:
            series = s
        if s != series or s not in (1, 2) or ns < 1 or dispatch < 1 or reductions < 1 or gc < 0:
            raise ValueError(f"invalid timing/counters: {line}")
        if job not in ANSWERS or answer != ANSWERS[job] or arm not in ARMS:
            raise ValueError(f"unexpected answer/arm: {line}")
        key = (rnd, job, arm)
        if key in rows:
            raise ValueError(f"duplicate row: {line}")
        rows[key] = ns
        sequence.append(key)
        count = (reductions, gc)
        if counters.setdefault((job, arm), count) != count:
            raise ValueError(f"work varied within {job}/{arm}: {line}")
    if series is None:
        raise ValueError(f"empty trial file {path}")
    expected = []
    for rnd in range(13):
        jobs = JOBS[max(rnd - 1, 0) % 3]
        arms = ORDERS[max(rnd - 1, 0) % 4]
        if series == 2:
            jobs = jobs[::-1]
            arms = arms[::-1]
        for job in jobs:
            expected.extend((rnd, job, arm) for arm in arms)
    if sequence != expected:
        raise ValueError(f"incomplete or unbalanced order in {path}")
    return series, rows, counters


def summarize(series, rows, counters):
    print(f"Series {series}")
    for job in ANSWERS:
        print(f"  {job}")
        for arm in ARMS:
            times = [rows[r, job, arm] for r in range(1, 13)]
            reductions, gc = counters[job, arm]
            print(f"    {arm:5s} {median(times)/1e6:8.3f} ms  {reductions:,} reductions  {gc:,} collections")
        for arm, ref in (("old","stock"), ("guard","old"), ("new","guard"), ("new","stock")):
            pct = [100 * (rows[r,job,arm]/rows[r,job,ref] - 1) for r in range(1,13)]
            print(f"    {arm}/{ref}: {median(pct):+.2f}% elapsed ({sum(v<0 for v in pct)}/12 faster; "
                  f"range {min(pct):+.2f}% to {max(pct):+.2f}%)")


def main(args):
    if not 1 <= len(args) <= 2:
        raise SystemExit("usage: python3 lookup-audit.py lookup-1.trials [lookup-2.trials]")
    seen = set()
    prior = None
    for path in args:
        series, rows, counters = validate(path)
        if series in seen or (prior is not None and prior != counters):
            raise ValueError("duplicate series or per-arm work changed between series")
        seen.add(series)
        summarize(series, rows, counters)
        prior = counters


if __name__ == "__main__":
    main(sys.argv[1:])
