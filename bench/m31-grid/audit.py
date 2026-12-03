"""Run beside the limb/ and zombie/ result directories."""
from pathlib import Path
from statistics import median
import sys

for host in sys.argv[1:] or ["limb", "zombie"]:
    folder = Path(host)
    rows = {}
    for line in (folder / "timings").read_text().splitlines():
        b, task, arm, ns, ticks, reductions, gc = line.split()
        assert int(ticks) > 0 and int(reductions) > 0 and int(gc) > 0
        key = (int(b), task, arm)
        assert key not in rows
        rows[key] = int(ns) / 1e6
    tasks = ["forest", "hill"]
    arms = ["rows", "flat"]
    assert set(rows) == {(b,t,a) for b in range(7) for t in tasks for a in arms}
    profiles = {}
    for line in (folder / "buckets").read_text().splitlines():
        fields = line.split()
        if fields[0] == "profile":
            _, b, task, arm = fields
            profile = profiles[int(b), task, arm] = {}
        elif fields[0] == "elapsed":
            ms_per_tick = int(fields[1]) / 1e6 / int(fields[2])
        elif fields[0] == "bucket":
            name = fields[1]
            calls, samples, ticks = map(int, fields[2:])
            profile[name] = (calls, ticks * ms_per_tick * calls / samples if samples else 0)
    print(host, "median milliseconds; paired elapsed saving")
    for task in tasks:
        totals = [[rows[b, task, a] for b in range(1, 7)] for a in arms]
        paired = [100*(1-f/r) for r,f in zip(*totals)]
        print(task, f"elapsed {median(totals[0]):.2f} -> {median(totals[1]):.2f}; "
              f"saving {median(paired):.2f}%, wins {sum(x>0 for x in paired)}/6")
        for arm in arms:
            p = [profiles[b,task,arm] for b in range(1,5)]
            n = 218181 if task == "forest" else 392191
            assert all(x['read'][0] == 1 and x['locateget'][0]+x['searchget'][0] == n for x in p)
            print(arm, f"read {median(x['read'][1] for x in p):.2f}; "
                  f"get {median(x['locateget'][1]+x['searchget'][1] for x in p):.2f}; calls {n}")
