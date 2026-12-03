"""Audit zombie's paired measurements. Run beside trials."""
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

blocks = defaultdict(dict)
dispatches = defaultdict(set)
collections = defaultdict(set)
work = defaultdict(set)
for line in Path("trials").read_text().splitlines():
    b, module, arm, ns, dispatch, reductions, gc, failed = line.split()
    b = int(b)
    assert module in ("avl", "bitseen") and arm in ("pre", "post")
    assert abs(int(reductions) - {"avl": 326801988, "bitseen": 136092707}[module]) <= 100
    assert int(failed) == 0 and int(ns) > 0 and int(gc) > 0 and int(dispatch) > 0
    pair = blocks[module, b]
    assert arm not in pair
    pair[arm] = int(ns) / 1e6
    if b:
        work[module].add(int(reductions))
        dispatches[module].add(int(dispatch))
        collections[module].add(int(gc))
assert set(blocks) == {(m, b) for m in ("avl", "bitseen") for b in range(13)}
assert all(set(r) == {"pre", "post"} for r in blocks.values())
for m in ("avl", "bitseen"):
    rows = [blocks[m, b] for b in range(1, 13)]
    improvements = [100*(1-r["post"]/r["pre"]) for r in rows]
    differences = [r["pre"]-r["post"] for r in rows]
    q1, _, q3 = quantiles(improvements, n=4, method="inclusive")
    print(m)
    for arm in ("pre", "post"):
        first = [p for r, p in zip(rows, improvements) if next(iter(r)) == arm]
        assert len(first) == 6
        print(f"  {arm}: median {median(r[arm] for r in rows):.3f} ms; "
              f"{arm}-first median saving {median(first):.2f}%")
    print(f"  paired saving {median(differences):.3f} ms, {median(improvements):.2f}% "
          f"(IQR {q1:.2f}–{q3:.2f}%, range {min(improvements):.2f}–{max(improvements):.2f}%, "
          f"wins {sum(x > 0 for x in differences)}/12)")
    print(f"  reductions {sorted(work[m])}, dispatches {sorted(dispatches[m])}, collections {sorted(collections[m])}")
