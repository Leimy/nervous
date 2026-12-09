"""Summarize matched Forest runs from the 9front driver (round zero is warmup)."""
from pathlib import Path
from statistics import median
import sys

N = 24
OLD_FALLBACK_MS = 15.0
pairs = {}
for line in Path(sys.argv[1]).read_text().splitlines():
    fields = line.split()
    rnd = int(fields[0])
    mode = fields[1]
    ns, msgs, ns_per, dispatches, reductions, gc, batches, native = map(int, fields[2:])
    key = rnd, mode
    assert key not in pairs and 0 <= rnd <= N and mode in ("baseline", "candidate")
    assert ns == msgs * ns_per and msgs == 286 and 0 < native <= 865270
    pairs[key] = (ns / 1e6, dispatches, reductions, gc, batches, native)
assert len(pairs) == (N + 1) * 2
def clocks(mode):
    return [pairs[i, mode][0] for i in range(1, N + 1)]
for mode in ("baseline", "candidate"):
    rows = [pairs[i, mode] for i in range(1, N + 1)]
    ts = sorted(clocks(mode))
    print(f"{mode}: median {median(ts):.3f} ms, middle 50% {ts[N//4]:.3f}–{ts[3*N//4-1]:.3f}")
    for idx, name in enumerate(("dispatches", "reductions", "collections", "native batches", "native pairs"), 1):
        values = [row[idx] for row in rows]
        print(f"  {name}: {min(values)}..{max(values)}")
    expected = 831892 if mode == "baseline" else 865270
    assert all(row[2] == 36254659 and row[5] == expected for row in rows), "unexpected work or native coverage"
    remaining = [865270 - row[5] for row in rows]
    print(f"  interpreted pairs: {min(remaining)}..{max(remaining)}")
old, new = clocks("baseline"), clocks("candidate")
d = [x-y for x, y in zip(old, new)]
r = [x/y for x, y in zip(old, new)]
print(f"paired median saved: {median(d):.3f} ms ({median(d)/OLD_FALLBACK_MS:.1%} of the previously measured ~15 ms)")
print(f"baseline-first median saved: {median(d[::2]):.3f} ms; candidate-first: {median(d[1::2]):.3f} ms")
print(f"matched median speedup: {median(r):.3f}x; end-to-end reduction: {median([1-y/x for x,y in zip(old,new)]):.1%}")
rd = [pairs[i, 'candidate'][2] - pairs[i, 'baseline'][2] for i in range(1, N + 1)]
print(f"matched reduction deltas: {min(rd)}..{max(rd)}")
