#!/usr/bin/env python3
"""Run from the stored results directory with Python 3."""
from pathlib import Path
from statistics import median, quantiles
from itertools import permutations

mods = ("avl", "byteseen", "bitseen")
for n in (64, 128, 256):
    text = Path(f"trials-{n}").read_text()
    trace = Path(f"hashes-{n}").read_text().splitlines()
    assert len(trace) == 4 and len({l.split()[0] for l in trace[1:]}) == 1
    rows = {}
    orders = {}
    for line in text.splitlines():
        w = line.split()
        if w[0] == "run":
            _, size, block, arm, mod = w
            b = int(block)
            assert int(size) == n and (arm,b,mod) not in rows
            row = rows[arm,b,mod] = {}
            orders.setdefault((arm,b), []).append(mod)
        elif w[0] == "elapsed":
            row["ms"], row["ticks"] = int(w[1])/1e6, int(w[2])
        elif w[0] == "bucket":
            row[w[1]] = tuple(map(int,w[2:]))
        elif w[0] == "collector":
            row["collections"], row["gc_ticks"] = map(int,w[1:])
        elif w[:2] == ["stats:", "dispatches"]:
            row["reductions"] = int(w[4])
        elif w[:2] == ["stats:", "GC"]:
            row["gc"], row["live"] = int(w[2]), int(w[-4])
            assert w[4:6] == ["0","failed;"]

    cells = n*n
    neighbors = [v for cell in range(1,cells)
                 for v in (cell-1 if cell%n else -1, cell+1 if cell%n!=n-1 else -1,
                           cell-n, cell+n) if 0<=v<cells]
    lookups = 4*n*(n-1)-2
    assert len(neighbors) == lookups
    expected = dict(read=1, locateget=cells+1, searchget=cells+lookups,
                    neighbors=cells-1, queue=2*cells+1, seenget=lookups, seenput=cells)
    assert len(rows)==54
    for arm, count in [("baseline",12),("diagnostic",6)]:
        for start in range(1,count+1,6):
            assert {tuple(orders[arm,b]) for b in range(start,start+6)} == set(permutations(mods))

    print(f"\n{n} x {n}. Median uninstrumented ms [Q1,Q3]; managed collections, peak collected live words, reductions")
    for mod in mods:
        rs = [row for (arm,b,key),row in rows.items() if key==mod]
        metrics = {(r["gc"],r["live"],r["reductions"]) for r in rs}
        assert len(metrics)==1, metrics
        v = [rows["baseline",b,mod]["ms"] for b in range(1,13)]
        lo,_,hi = quantiles(v,n=4,method="inclusive")
        print(mod, f"{median(v):.2f} [{lo:.2f},{hi:.2f}]", *metrics.pop())
    print("Median within-block speedup, ms saved and wins for the second representation")
    for x,y in [("avl","byteseen"),("avl","bitseen"),("byteseen","bitseen")]:
        pairs = [(rows["baseline",b,x]["ms"],rows["baseline",b,y]["ms"]) for b in range(1,13)]
        print(x,y,round(median(a/b for a,b in pairs),3),
              round(median(a-b for a,b in pairs),2),sum(a>b for a,b in pairs),"/12")
    print("Median directly timed diagnostic ms: total, visited lookup, visited insertion, GC, grid lookup, FIFO")
    for mod in mods:
        samples=[]
        for b in range(1,7):
            r=rows["diagnostic",b,mod]
            assert r["collections"]==r["gc"]
            for k,count in expected.items():
                assert r[k][:2]==(count,count)
            unit=r["ms"]/r["ticks"]
            ticks=(r["seenget"][2],r["seenput"][2],r["gc_ticks"],
                   r["locateget"][2]+r["searchget"][2],r["queue"][2])
            samples.append((r["ms"],*(t*unit for t in ticks)))
        print(mod, *(f"{median(v):.2f}" for v in zip(*samples)))
    print("Calculated binary payload bytes: skipped prefixes on lookup, final binary built per insertion summed across traversal")
    for name,bits in [("byteseen",1),("bitseen",8)]:
        print(name,sum(cell//bits for cell in neighbors),cells*((cells+bits-1)//bits))
