"""Summarize the numbered event and sample records emitted by run.rc."""
import math
import statistics
import sys
from collections import defaultdict
from pathlib import Path

events = defaultdict(dict)
rows = defaultdict(list)
for line in Path(sys.argv[1]).read_text().splitlines():
    trial, kind, *rest = line.split()
    if kind == "event":
        name, t = rest
        assert name not in events[trial]
        events[trial][name] = int(t)
    elif kind == "sample":
        rows[trial].append(tuple(map(int, rest)))
    else:
        raise ValueError(line)
assert events and events.keys() == rows.keys()

def percentile(values, p):
    return sorted(values)[math.ceil(p * len(values)) - 1]

buckets = defaultdict(list)
durations = defaultdict(list)
for trial, e in sorted(events.items()):
    trigger = "faultrequest" if "faultrequest" in e else "restart"
    names = ["issue", "lost", trigger, "discovered", "read", "ack"]
    assert list(e) == names and sorted(e.values()) == list(e.values())
    samples = rows[trial]
    assert samples[0][1] < e["issue"]-2500000 and samples[-1][3] > e["ack"]+2500000
    for j, (i, due, start, end) in enumerate(samples):
        assert j == i and due <= start <= end
        if i:
            assert due - samples[j-1][1] == 20000 and samples[j-1][3] <= start
        key = "before" if due < e["issue"] else "during" if due < e["ack"] else "after"
        buckets[key].append((end-due, end-start))
    for a,b in [("issue","lost"), ("lost","read"), (trigger,"read"), (trigger,"ack"), ("read","ack")]:
        durations[a+" to "+b].append((e[b]-e[a])/1000)

for key, v in durations.items():
    print(key, "ms", ", ".join(f"{x:.1f}" for x in v), "median", round(statistics.median(v),1))
print("phase count scheduled-to-reply p50/p95/p99/max (ms) and issued-to-reply p99 (ms)")
for key in ("before","during","after"):
    v, rpc = zip(*buckets[key])
    print(key, len(v), *[f"{percentile(v,p)/1000:.2f}" for p in (.5,.95,.99,1)],
          f"{percentile(rpc,.99)/1000:.2f}")
