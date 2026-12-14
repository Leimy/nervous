"""Verify the Forest controls and summarize matched trial medians."""
from pathlib import Path
from statistics import median

base = Path(__file__).parent
labels = ("m35", "alloc", "frames", "matches", "bulk", "off")
expected = {"main": (2015493, 1748415), "part2": (34194560, 33927482)}
rows = {}
for line in (base / "zombie.tsv").read_text().splitlines():
    r, job, mode, *fields = line.split()
    key = (int(r), job, mode)
    assert key not in rows and mode in labels
    rows[key] = v = list(map(int, fields))
    (ns, red, native, dispatch, gc, procs, msgs, sleeps, sites, batches,
     pause, resume, words, entries, returns, cont, arms) = v
    bulk = mode in ("bulk", "off")
    assert ns > 0 and red == expected[job][bulk] and dispatch > 0
    assert (procs, msgs) == ((2, 0) if bulk else (3, 286))
    assert pause == resume
    if mode == "off":
        assert not any((sites, native, batches, pause, words, entries, returns, cont, arms))
    else:
        assert 0 < native <= red and min(sites, batches, pause) > 0
        assert (entries > 0 and returns > 0 and cont > 0) == (mode in ("frames","matches","bulk"))
        assert (arms > 0) == (job == "main" and mode in ("matches","bulk"))
assert len(rows) == 396
for job in expected:
    print(job)
    times = {}
    for mode in labels:
        samples = [rows[r, job, mode] for r in range(33)][1:]
        times[mode] = [row[0]/1e6 for row in samples]
        print(f"{mode:8s} {median(times[mode]):.5f} ms",
              "GC, sleeps, native, words, entries, returns, continued, exits:",
              *(median(row[k] for row in samples) for k in (4,7,2,12,13,14,15,16)))
    for start, end in (("m35","alloc"),("alloc","frames"),("frames","matches"),
                       ("m35","matches"),("matches","bulk"),("m35","bulk"),("off","bulk")):
        a,b = times[start],times[end]
        delta = [x-y for x,y in zip(a,b)]
        print(f"{start} to {end}: {100*(1-median(b)/median(a)):.2f}% saved, "
              f"{median(a)/median(b):.3f}x, paired saving {median(delta):.5f} ms, "
              f"{sum(x>0 for x in delta)}/32 wins")
