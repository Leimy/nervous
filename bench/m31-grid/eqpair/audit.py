"""Check the trial order and answers; report run medians and paired savings."""
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median
import sys

samples = defaultdict(dict)
orders = defaultdict(list)
for line in Path(sys.argv[1]).read_text().splitlines():
    block, mode, arm, ns, reductions, collections, answer = line.split()
    assert answer == "1242" and int(ns) > 0 and int(reductions) > 0
    if block == "0":
        continue
    rows = samples[mode, arm]
    assert block not in rows
    rows[block] = (int(ns) / 1_000_000, int(reductions), int(collections))
    orders[mode, block].append(arm)

print("interval arm median_ms median_paired_saving_pct faster_pairs reductions collections")
for mode in ("prepared", "input"):
    counts = Counter(tuple(order) for (m, _), order in orders.items() if m == mode)
    assert len(counts) == 6 and set(counts.values()) == {2}
    baseline = samples[mode, "before"]
    for arm in ("before", "executor", "after"):
        rows = samples[mode, arm]
        assert len(rows) == 12 and rows.keys() == baseline.keys()
        savings = [100 * (1 - ms / baseline[b][0]) for b, (ms, _, _) in rows.items()]
        costs = {(r, g) for _, r, g in rows.values()}
        assert len(costs) == 1
        print(mode, arm, round(median(ms for ms, _, _ in rows.values()), 3),
              round(median(savings), 2), sum(p > 0 for p in savings), *costs.pop())
