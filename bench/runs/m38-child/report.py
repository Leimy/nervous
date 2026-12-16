"""Verify child-call runs and print warm times from saved or fresh samples."""
import gzip
import sys
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median

refs = {
    "fits": (1056605990400, 517366),
    "suffix": (1067791283712, 524038),
    "long": (1559605100544, 870982),
    "short": (68094706176, 43654),
    "medium": (263944415232, 123718),
    "near": (928895901696, 443974),
    "mixed": (810669368832, 457318),
}
main = ("fits", "suffix", "long")
modes = ("prior", "off", "on")


def report(root):
    host, arch = (root / "host").read_text().split()
    assert arch in ("arm64", "amd64")
    times, launches = defaultdict(list), defaultdict(list)
    waits = defaultdict(list)
    counters = defaultdict(Counter)
    seen = set()
    with gzip.open(root / "jobs.gz", "rt") as f:
        groups = f.read().split("series ")[1:]
    for g in groups:
        lines = g.splitlines()
        kind, k, job, mode = lines[0].split()
        k = int(k)
        key = kind, k, job, mode
        assert key not in seen and mode in modes
        seen.add(key)
        answer, cost = refs[job]
        assert list(map(int, lines[1:25])) == [answer] * 24, key
        if kind == "peer":
            cost += 1050009
        count = i = 0
        worker = total = None
        for line in lines[25:]:
            tag, *rest = line.split()
            v = list(map(int, rest))
            if tag == "worker":
                assert worker is None
                worker, = v
            elif tag == "gap":
                gc, ticks, n = v
                count += n
                waits[job, mode].extend([ticks * 1e6 / hz] * n)
            elif tag == "total":
                total, elapsed, longest, maximum, extra = v
                assert maximum == 1000 and not extra, (key, v)
            else:
                assert tag == "row" and worker and v[0] == i
                (_, hz, _, red, gc, disp, sites, native, pauses, resumes, entries,
                 returned, continued, direct, retries, reentered, child, suffix) = v
                assert red == cost and native > 0 and hz > 0, (key, v)
                if mode != "on" or arch == "amd64":
                    assert child == suffix == 0, (key, v)
                if arch == "amd64":
                    assert direct == 0
                if i >= 8 and kind == "time":
                    if arch == "arm64" and mode == "on" and job in main:
                        assert child > 0, (key, v)
                    t = worker * 1e6 / hz
                    times[job, mode].append(t)
                    launches[job, mode, k].append(t)
                    counters[job, mode][tuple(v[4:])] += 1
                i += 1
                worker = None
        assert i == 24
        if kind == "peer":
            assert count == total and total > 0
    expected = {(kind, k, job, mode)
                for kind in (["time", "peer"] if arch == "arm64" else ["time"])
                for job in (main if kind == "peer" else refs)
                for k in range(1, 33) for mode in modes}
    assert expected == seen, expected ^ seen
    print(host, arch, "warm worker microseconds")
    print("entry prior off on off/on wins pairs native.off native.on saves suffix")
    for job in refs:
        if arch == "amd64":
            assert counters[job, "off"] == counters[job, "on"]
        pair_count = 32
        wins = sum(median(launches[job, "on", k]) < median(launches[job, "off", k])
                   for k in range(1, pair_count + 1))
        prior, off, on = (median(times[job, mode]) for mode in modes)
        old, new = (counters[job, mode].most_common(1)[0][0] for mode in modes[1:])
        print(job, f"{prior:.2f} {off:.2f} {on:.2f} {off/on:.3f}", wins,
              pair_count, old[3], new[3], new[-2], new[-1])
    if (root / 'outer.gz').exists():
        outer = defaultdict(list)
        with gzip.open(root / 'outer.gz', 'rt') as f:
            for group in f.read().split('series ')[1:]:
                lines = group.splitlines()
                k, name, mode = lines[0].split()
                assert len(lines) == 49
                assert list(map(int, lines[1:25])) == [refs[name][0]] * 24
                for i, row in enumerate(lines[25:]):
                    tag, t, hz, ns, cost, gc, dispatches = row.split()
                    assert tag == 'row' and int(t) == i and int(cost) == refs[name][1]
                    if i >= 8:
                        outer[name, mode].append(int(ns) * 1e6 / int(hz))
        print('launcher-only prior default')
        for name in (*main, "mixed"):
            assert all(len(outer[name, m]) == 512 for m in ("prior", "live"))
            print(name, *(f"{median(outer[name, m]):.2f}" for m in ("prior", "live")))
    if waits:
        print("entry peer-p99-us prior off on intervals.on")
        for job in main:
            vals = [sorted(waits[job, mode]) for mode in modes]
            print(job, *(f"{v[int(.99 * len(v))]:.3f}" for v in vals), len(vals[-1]))


if __name__ == "__main__":
    for arg in sys.argv[1:] or ["limb", "zombie"]:
        report(Path(arg))
    if Path("otp.gz").exists():
        with gzip.open("otp.gz", "rt") as f:
            rows = [tuple(map(int, row.split())) for row in f]
        print("mac OTP 29 warm worker microseconds")
        for size in (75, 76, 128):
            ns = [t for i, n, t in rows if n == size and i >= 8]
            assert len(ns) == 512
            print(size, f"{median(ns) / 1000:.2f}")
