"""Summarize matched limb trials and independent OTP medians."""
from statistics import median
from pathlib import Path

base = Path(__file__).parent
def rows(name):
    return [line.split() for line in (base / name).read_text().splitlines()
            if int(line.split()[0]) != 0]

limb, mac = rows("limb.tsv"), rows("mac.tsv")
for job in ("main", "part2", "sonar", "heap_fair", "point_fair"):
    samples = [r for r in limb if r[1] == job]
    before, after = [[r for r in samples if r[2] == mode]
                     for mode in ("before", "after")]
    ref = [r for r in mac if r[1] == job]
    for series in before, after, ref:
        assert [int(r[0]) for r in series] == list(range(1, 25))
    assert len(set(r[5] for r in samples)) == 1
    assert all(r[10] == r[11] for r in samples)
    if job.endswith("_fair"):
        assert all(int(r[12]) > 0 for r in after)
    old, new, erl = [median(int(r[3]) for r in series) / 1e6
                     for series in (before, after, ref)]
    saved = [(int(a[3]) - int(b[3])) / 1e6 for a,b in zip(before,after)]
    print(job, f"{old:.4f} -> {new:.4f} ms, {old/new:.3f}x, OTP {erl:.4f} ms, "
          f"ratio {new/erl:.3f}, paired saving {median(saved):.4f} ms, "
          f"{sum(d > 0 for d in saved)}/24 wins, words {median(int(r[12]) for r in after)}")
