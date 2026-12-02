"""Audit saved counter trials and compare client scheduled-to-reply percentiles."""
from bisect import bisect_right
from collections import Counter
import csv
import math
from pathlib import Path
from random import Random
import re
import runpy
from statistics import median
import sys

if len(sys.argv) not in (3, 4):
    sys.exit("usage: analyze.py results counter-load-report.py [150|450]")
expected_rate = int(sys.argv[3]) if len(sys.argv) == 4 else 150
assert expected_rate in (150, 450)
root = Path(sys.argv[1])
audit = runpy.run_path(sys.argv[2])['audit']
policies = ('base', 'timer')
orders = (root / 'orders.rc').read_text().splitlines()
assert len(orders) == 25
assert all(line.split()[:2] == ['pair', str(i)] and sorted(line.split()[2:]) == list(policies)
           for i, line in enumerate(orders))
assert sum(line.split()[2] == 'timer' for line in orders[1:]) == 12
expected = {f'{b}.{mode}' for b in range(25) for mode in policies}
assert {p.name for p in (root / 'trials').iterdir()} == expected

def percentile(values, p):
    return sorted(values)[math.ceil(len(values)*p/100)-1]

def milliseconds(ns):
    return round(ns/1e6, 3)

def phases(row):
    return (row['issued']-row['due'], row['sent']-row['issued'], row['done']-row['sent'])

trials = []
rows_by_mode = {m: [] for m in policies}
blocks = {m: [] for m in policies}
for b in range(25):
    for pos, mode in enumerate(orders[b].split()[2:], start=1):
        folder = root/'trials'/f'{b}.{mode}'
        assert (folder/'config').read_text().split() == ['split','2','1','0',str(expected_rate),'480']
        case, rate, rows = audit(folder)
        assert len(rows) == 480 and case == 'split' and rate == expected_rate
        assert Counter(r['op'] for r in rows.values()) == {0:240,1:240}
        assert "'load_ok" in (folder/'client.log').read_text().splitlines()
        log = (folder/'server.log').read_text()
        assert 'scheduler: interrupted' in log and re.search(r'processes .* 0 faulted,',log)
        assert len(re.findall(r'^stats: messages \d+ sent,',log,re.M)) == 1
        dispatch = re.findall(r'^stats: sched (\d+): dispatches (\d+),',log,re.M)
        assert [i for i, _ in dispatch] == list('0123')
        values = sorted(r['done']-r['due'] for r in rows.values())
        hz = 480e9/(max(r['done'] for r in rows.values())-rows[0]['due'])
        trials.append(dict(block=b, position=pos, mode=mode, replies_s=hz,
                           p95_ms=milliseconds(percentile(values,95)), p99_ms=milliseconds(percentile(values,99))))
        if b:
            rows_by_mode[mode].extend(rows.values())
            blocks[mode].append(values)
with (root/'trials.csv').open('w') as f:
    writer = csv.DictWriter(f, trials[0].keys())
    writer.writeheader()
    writer.writerows(trials)

for mode, rows in rows_by_mode.items():
    group = [r for r in trials if r['block'] and r['mode']==mode]
    print(mode,'replies/s',round(median(r['replies_s'] for r in group),2))
    for name, chosen in [('all',rows),('read',[r for r in rows if r['op']==0]),
                         ('increment',[r for r in rows if r['op']==1])]:
        delays=[r['done']-r['due'] for r in chosen]
        print(mode, name, len(chosen),'p50/95/99 ms',[milliseconds(percentile(delays,p)) for p in [50,95,99]])
    for name, stage in zip(['due_to_issued','issued_to_sent','sent_to_done'],zip(*(phases(r) for r in rows))):
        print(mode,name,'p95/99 ms',[milliseconds(percentile(stage,p)) for p in [95,99]])
    slow = sorted(rows,key=lambda r:r['done']-r['due'],reverse=True)[:math.ceil(len(rows)*.05)]
    sums = [sum(stage) for stage in zip(*(phases(r) for r in slow))]
    print(mode,'slowest 5% time shares',[round(100*s/sum(sums),1) for s in sums])

for mode in policies:
    gaps = []
    for b in range(1,25):
        _, _, r = audit(root/'trials'/f'{b}.{mode}')
        gaps.extend(r[i]['issued']-r[i-1]['issued'] for i in range(1,len(r)))
    print(mode, 'issue gaps >=15/20 ms', *(sum(g>=x*10**6 for g in gaps) for x in (15,20)), 'max ms',milliseconds(max(gaps)))
# Resample entire *paired trials* to retain within-trial queueing and pacing.
# Binary search gives the exact nearest-rank quantile of the weighted union.
def weighted_quantile(ordered_values, selected, rank):
    lo, hi = 0, len(ordered_values)-1
    while lo < hi:
        mid = (lo+hi)//2
        t = ordered_values[mid]
        count = sum(weight*bisect_right(values,t) for values, weight in selected)
        if count >= rank:
            hi = mid
        else:
            lo = mid+1
    return ordered_values[lo]

ordered = {m:sorted(x for block in blocks[m] for x in block) for m in policies}
rng = Random(7813)
diffs = {95:[],99:[]}
for _ in range(4000):
    weights = Counter(rng.choices(range(24),k=24))
    selected = {m:[(blocks[m][i],w) for i,w in weights.items()] for m in policies}
    for p in diffs:
        rank = math.ceil(24*480*p/100)
        by_mode = [weighted_quantile(ordered[m],selected[m],rank) for m in policies]
        diffs[p].append(by_mode[1]-by_mode[0])
for p, dist in diffs.items():
    before, after = [percentile(ordered[m],p) for m in policies]
    wins = sum(percentile(y,p)<percentile(x,p) for x,y in zip(blocks['base'],blocks['timer']))
    print('pooled p'+str(p),'delta ms',milliseconds(after-before),'%',round(100*(after/before-1),2),
          '95% paired bootstrap ms',[milliseconds(percentile(dist,q)) for q in (2.5,97.5)],
          'faster pairs',wins,'of 24')
