#!/usr/bin/env python3
"""Run beside trials and traces.sha1. All times are guest milliseconds."""
from pathlib import Path
from statistics import median, quantiles

rows = []
for line in Path("trials").read_text().splitlines():
    w = line.split()
    if w[0] == "run":
        row = dict(block=int(w[1]), arm=w[2], mod=w[3])
        rows.append(row)
    elif w[0] == "elapsed":
        row["ms"] = int(w[1])/1e6
        row["ticks"] = int(w[2])
    elif w[0] == "collector":
        row["timed_gc"], row["gc_ticks"] = map(int, w[1:])
    elif w[0] == "bucket":
        row[w[1]] = tuple(map(int, w[2:]))
    elif w[:2] == ["stats:", "GC"]:
        assert w[4:6] == ["0", "failed;"]
        row["gc"] = int(w[2])
        row["live"] = int(w[-4])
    elif w[:2] == ["stats:", "dispatches"]:
        row["reductions"] = int(w[4])

mods = ["avl", "byteseen", "bitseen"]
timed = [r for r in rows if r["arm"] == "baseline"]
profile = [r for r in rows if r["arm"] == "diagnostic"]
assert len(timed) == 54 and len(profile) == 18
for series in (timed, profile):
    for i in range(0, len(series), 18):
        orders = []
        for j in range(i, i+18, 3):
            group = series[j:j+3]
            assert [r["block"] for r in group] == [(j-i)//3+1]*3
            orders.append(tuple(r["mod"] for r in group))
        assert len(set(orders))==6 and all(set(p)==set(mods) for p in orders)
hashes = [line.split()[0] for line in Path("traces.sha1").read_text().splitlines()]
assert len(hashes)==3 and len(set(hashes))==1
counts = dict(read=1, locateget=4097, searchget=20222, neighbors=4095,
              queue=8193, seenget=16126, seenput=4096)
for r in profile:
    assert r["gc"] == r["timed_gc"]
    for key, expected in counts.items():
        assert r[key][:2] == (expected,expected)
print("module median_ms Q1 Q3 reductions collections peak_live_words")
for mod in mods:
    group = [r for r in rows if r["mod"]==mod]
    metrics = {(r["reductions"], r["gc"], r["live"]) for r in group}
    assert len(metrics)==1
    x = [r["ms"] for r in timed if r["mod"]==mod]
    q1, _, q3 = quantiles(x,n=4,method="inclusive")
    print(mod, *(f"{v:.3f}" for v in [median(x),q1,q3]), *metrics.pop())

pairs = [{r["mod"]:r["ms"] for r in timed[i:i+3]} for i in range(0,len(timed),3)]
for old, new in [("avl","byteseen"),("avl","bitseen"),("bitseen","byteseen")]:
    saved = [p[old]-p[new] for p in pairs]
    ratio = [p[old]/p[new] for p in pairs]
    print(old, "to", new, "paired ms saved",round(median(saved),3),
          "speedup",round(median(ratio),3), "wins",sum(v>0 for v in saved),"/",len(saved))

print("Direct diagnostic times in ms (diagnostic interval applies to each term).")
print("module total visited-get visited-put gc grid-get fifo")
for mod in mods:
    values=[]
    for r in profile:
        if r["mod"]!=mod: continue
        scale=r["ms"]/r["ticks"]
        grid=r["locateget"][2]+r["searchget"][2]
        values.append((r["ms"], *(scale*t for t in (r["seenget"][2],r["seenput"][2],
                         r["gc_ticks"],grid,r["queue"][2]))))
    print(mod, *(f"{median(col):.3f}" for col in zip(*values)))
