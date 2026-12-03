#!/usr/bin/env python3
"""Audit the 64 matched runs. Invoke in the directory containing trials."""
from pathlib import Path
from statistics import median, quantiles

rows = {}
for line in Path("trials").read_text().splitlines():
    word = line.split()
    if word[0] == "run":
        key = (int(word[1]), word[2])
        assert key not in rows
        row = rows[key] = {}
    elif word[0] == "elapsed":
        row["ms"] = int(word[1]) / 1e6
        row["ticks"] = int(word[2])
    elif word[0] == "collector":
        assert int(word[1]) == 581
        row["gc"] = int(word[2])
    elif word[0] == "bucket":
        row[word[1]] = tuple(map(int, word[2:]))
    elif word[:2] == ["stats:", "dispatches"]:
        assert int(word[4]) == 16506818
        row["work"] = True
    elif word[:2] == ["stats:", "GC"]:
        assert word[2:6] == ["581", "collections,", "0", "failed;"]
        row["collections"] = True

arms = ("base", "gc", "sparse", "full")
expected = dict(read=1, locateget=4097, searchget=20222, neighbors=4095,
                queue=8193, seenget=16126, seenput=4096)
blocks = range(1, 17)
assert len(rows) == 64
def spread(values):
    lo, _, hi = quantiles(values, n=4, method="inclusive")
    return f"{median(values):.3f} [{lo:.3f}, {hi:.3f}]"

print("Elapsed ms, median [Q1, Q3]; median paired change from base (%)")
for arm in arms:
    values = []
    delta = []
    for b in blocks:
        row = rows[b, arm]
        assert row["work"] and row["collections"]
        assert 23900 < row["ticks"] / row["ms"] < 24100
        values.append(row["ms"])
        delta.append(100*(row["ms"]/rows[b,"base"]["ms"]-1))
    print(arm, spread(values), f"{median(delta):+.2f}")

groups = {arm: {} for arm in arms[1:]}
for arm, result in groups.items():
    for b in blocks:
        row = rows[b,arm]
        fraction = {"gc": row["gc"]/row["ticks"]}
        if arm != "gc":
            for name, wanted in expected.items():
                calls, samples, ticks = row[name]
                assert calls == wanted
                if arm == "full" or name == "read":
                    assert samples == calls
                else:
                    assert calls//16 <= samples <= (calls+15)//16
                fraction[name] = (ticks * calls/samples) / row["ticks"]
            fraction["other"] = 1 - sum(fraction.values())
            assert 0 < fraction["other"] < 1
            fraction["grid"] = fraction["locateget"] + fraction["searchget"]
            fraction["visited"] = fraction["seenget"] + fraction["seenput"]
        for name, part in fraction.items():
            result.setdefault(name, []).append((part*rows[b,"base"]["ms"], 100*part))
    print("\n"+arm+": estimated baseline ms [Q1, Q3], median % of runtime")
    for name, pairs in result.items():
        times, shares = zip(*pairs)
        print(name, spread(times), f"{median(shares):.2f}")
