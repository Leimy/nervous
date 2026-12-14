"""Validate matched trials and report elapsed-time medians in milliseconds."""
from pathlib import Path
from statistics import median

base = Path(__file__).parent


def read(filename):
    rows = {}
    for line in (base / filename).read_text().splitlines():
        n, job, build, *values = line.split()
        key = (int(n), job, build)
        assert key not in rows and len(values) == 9
        rows[key] = list(map(int, values))
    return rows


timed, probes = read("timed.tsv"), read("probe.tsv")
repeat = read("repeat.tsv")
mac = [line.split() for line in (base / "mac.tsv").read_text().splitlines()]
assert len(timed) == 132 and len(probes) == 16
for job, expected in (("main", 2015493), ("part2", 34194560)):
    before, after = [], []
    for n in range(33):
        for mode, times in (("before", before), ("after", after)):
            ns, total, native, pauses, gc, words, exits, arms, calls = timed[n, job, mode]
            assert total == expected and ns > 0 and 0 < native <= total and pauses > 0
            assert calls == 0 and exits >= arms
            assert (arms > 0) == (job == "main" and mode == "after")
            assert repeat[n,job,mode][1:] == timed[n,job,mode][1:]
            if n:
                times.append(ns / 1e6)
    old, new = median(before), median(after)
    savings = [a-b for a, b in zip(before, after)]
    print(f"{job}: {old:.5f} -> {new:.5f} ms, {100*(new/old-1):+.2f}% time, "
          f"{old/new:.3f}x, median paired saving {median(savings):.5f} ms, "
          f"{sum(x>0 for x in savings)}/32 wins")
    ref = [r for r in mac if r[1] == job]
    assert [int(r[0]) for r in ref] == list(range(25))
    assert all(r[2] == ("327" if job == "main" else "1242") for r in ref)
    erl = median(int(r[3]) for r in ref[1:])/1e6
    print(f"Mac OTP {erl:.5f} ms, ratio {new/erl:.3f}x")
    for mode in ("before", "after"):
        print("repeat", mode, median(repeat[n,job,mode][0] for n in range(1,33))/1e6)
    if job == "main":
        print(f"vs 1.52 ms: {new-1.52:+.5f} ms, "
              f"{100*(old-new)/(old-1.52):.1f}% of target saving")
for mode in ("before", "after"):
    samples = [probes[n,"main",mode] for n in range(1,9)]
    assert all(r[1:8] == timed[1,"main",mode][1:8] for r in samples)
    print(mode, "scan lookups", [r[8] for r in samples])
