"""Audit saved results and print timings (ms). Run alongside the sample files."""
from collections import Counter
from pathlib import Path
from random import Random
from statistics import median

arms = ["full_call", "full_inline", "short_call", "short_inline"]

def read(path, native=False):
    blocks = {}
    for line in Path(path).read_text().splitlines():
        if line.startswith("OTP "):
            assert native and "jit schedulers 1" in line
            continue
        block, arm, duration, *other = line.split()
        expected = 22044 if arm.startswith("full") else 124999
        assert arm in arms and int(other[-1]) == expected
        block = int(block)
        sample = blocks.setdefault(block, {})
        assert arm not in sample and int(duration) > 0
        if not native:
            assert len(other) == 4 and int(other[2]) == 0
        sample[arm] = [int(duration) / (1000 if native else 1e6), *map(int, other)]
    assert set(blocks) == set(range(25))
    assert all(set(b) == set(arms) for b in blocks.values())
    del blocks[0]
    assert len(Counter(tuple(b) for b in blocks.values())) == 24
    return list(blocks.values())

def deltas(blocks, left, right):
    return [b[left][0] - b[right][0] for b in blocks]

def interval(left, right):
    # The two machines ran separate series. Resample within-machine pairs
    # jointly and each machine independently of the other.
    rng = Random(79)
    diff = sorted(median(rng.choices(left, k=len(left))) -
                  median(rng.choices(right, k=len(right))) for _ in range(10000))
    return diff[249], diff[9749]

otp = read("otp.log", True)
series = {k: read(k + ".trials") for k in ["boundary", "entry", "plain"]}
for name, blocks in [*series.items(), ("otp", otp)]:
    print(name, {a: round(median(b[a][0] for b in blocks), 3) for a in arms})
    for left, right in [("full_call", "full_inline"), ("full_call", "short_call"),
                        ("short_call", "short_inline")]:
        ds = deltas(blocks, left, right)
        print(left, "-", right, round(median(ds), 3), "positive pairs", sum(x > 0 for x in ds))
for b in series["boundary"]:
    for left, right in [("full_call", "full_inline"), ("short_call", "short_inline")]:
        assert b[left][1:] == b[right][1:]
    assert b["full_call"][1:4] == [73238, 73238495, 0]
coverage = [line.split()[2:] for line in Path("boundary.batch").read_text().splitlines()]
assert coverage == [["192237", "9347511"]] * 2
for left, right in [("full_call", "short_call"), ("short_call", "short_inline"),
                    ("full_call", "full_inline")]:
    g, e = (deltas(rows, left, right) for rows in [series["boundary"], otp])
    lo, hi = interval(g, e)
    print("excess", left, "-", right, "%.3f [%.3f, %.3f]" % (median(g) - median(e), lo, hi))
