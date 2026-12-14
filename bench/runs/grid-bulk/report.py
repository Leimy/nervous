"""Check the paired Forest samples and summarize durations in milliseconds."""
from pathlib import Path
from statistics import median

path = Path(__file__).parent
for file in ("limb.tsv", "repeat.tsv"):
    data = {}
    for line in (path / file).read_text().splitlines():
        n, job, mode, *fields = line.split()
        key = (int(n), job, mode)
        assert key not in data and len(fields) == 9
        data[key] = list(map(int, fields))
    assert len(data) == 132
    for job in ("main", "part2"):
        series = []
        for mode in ("before", "after"):
            rows = [data[i, job, mode] for i in range(33)]
            for ns, total, native, dispatch, gc, procs, msgs, sleeps, arms in rows:
                assert ns > 0 and 0 < native <= total and dispatch > 0
                assert (procs, msgs) == ((3, 286) if mode == "before" else (2, 0))
                assert (arms > 0) == (job == "main")
            series.append([r[0] / 1e6 for r in rows[1:]])
            print(file, job, mode, "GC, processes, messages, sleeps",
                  *(median(r[i] for r in rows[1:]) for i in range(4,8)))
        old, new = series
        a, b = map(median, series)
        savings = [x-y for x,y in zip(old,new)]
        print(f"  {a:.6f} -> {b:.6f} ms, {100*(1-b/a):.1f}% saved, "
              f"paired median {median(savings):.6f} ms, {sum(x>0 for x in savings)}/32 wins, "
              f"{sum(x<1 for x in new)}/32 under 1 ms")

mac = [s.split() for s in (path / "mac.tsv").read_text().splitlines()]
for job, answer in (("main","327"), ("part2","1242")):
    reference = [r for r in mac if r[1]==job]
    assert [int(r[0]) for r in reference]==list(range(25))
    assert all(r[2]==answer for r in reference)
    erlang = median(int(r[3]) for r in reference[1:])/1e6
    pairs = []
    for file in ("limb.tsv", "repeat.tsv"):
        rows = [l.split() for l in (path / file).read_text().splitlines()]
        t = {(r[0], r[2]):int(r[3])/1e6 for r in rows if r[1]==job}
        pairs.extend((t[str(n),"before"],t[str(n),"after"]) for n in range(1,33))
    before, after = map(median,zip(*pairs))
    print(job, f"pooled {before:.6f} -> {after:.6f} ms, "
          f"{100*(1-after/before):.1f}% saved, "
          f"{sum(y<1 for x,y in pairs)}/64 under 1 ms, "
          f"Mac {erlang:.6f} ms, ratio {after/erlang:.3f}x")
