from pathlib import Path
from statistics import median
import re

rows = {}
for line in Path("trials").read_text().splitlines():
    block, n, build = line.split()[:3]
    key = int(block), int(n), build
    assert key not in rows
    ns = re.search(r'messages 1 sent, 0 dropped to dead pids, (\d+) ns per message', line)
    counts = re.search(r'stats: dispatches (\d+), reductions (\d+)', line)
    assert ns and counts and 'GC 0 collections, 0 failed' in line
    rows[key] = int(ns[1])/1e6, tuple(map(int, counts.groups()))
assert len(rows) == 100
for n, expected in [(700000, (5603, 5600104)), (7000000, (56003, 56000104))]:
    for b in range(25):
        for v in ("baseline", "nervous"):
            assert rows[b,n,v][1] == expected
    pairs = [(rows[b,n,'baseline'][0],rows[b,n,'nervous'][0]) for b in range(1,25)]
    a = median(x for x,y in pairs)
    c = median(y for x,y in pairs)
    print(n, "median baseline and prototype ms", a, c, "speedup", a/c,
          "paired wins", sum(y<x for x,y in pairs), "median paired saving ms", median(x-y for x,y in pairs))
