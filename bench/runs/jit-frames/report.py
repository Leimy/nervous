"""Validate the run structure and compare medians. Round zero warms up."""
from pathlib import Path
from statistics import median

base = Path(__file__).parent


def rows(name):
    return [line.split() for line in (base / name).read_text().splitlines()
            if int(line.split()[0]) != 0]


limb, mac = rows("limb.tsv"), rows("mac.tsv")
for job in ("main", "part2", "sonar", "through_fair", "heap_fair", "point_fair"):
    samples = [r for r in limb if r[1] == job]
    before, after = [[r for r in samples if r[2] == mode]
                     for mode in ("before", "after")]
    ref = [r for r in mac if r[1] == job]
    for series in before, after, ref:
        assert [int(r[0]) for r in series] == list(range(1, 25))
    assert len(set(r[5] for r in samples)) == 1
    assert all(r[10] == r[11] for r in samples)
    if job in ("main", "part2", "through_fair"):
        assert all(all(int(v) > 0 for v in r[12:16]) for r in after)
    if job == "sonar":
        assert all(min(int(r[15]),int(r[16])) > 0 for r in after)
    old, new, erl = [median(int(r[3]) for r in series) / 1e6
                     for series in (before, after, ref)]
    saved = [(int(a[3]) - int(b[3])) / 1e6 for a,b in zip(before,after)]
    print(job, f"{old:.5f} -> {new:.5f} ms, {old/new:.3f}x, OTP {erl:.5f} ms, "
          f"ratio {new/erl:.3f}, paired saving {median(saved):.5f} ms, "
          f"{sum(d > 0 for d in saved)}/24 wins")
    if old > erl:
        print(f"  gap closed: {100*(old-new)/(old-erl):.1f}%")
    for mode in (before,after):
        print(" ", mode[0][2], "reductions, GC, native, words, entry, return, continuation, tail",
              *(median(int(r[j]) for r in mode) for j in (5,6,9,12,13,14,15,16)))
