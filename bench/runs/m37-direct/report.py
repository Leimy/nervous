"""Validate complete trials and report matched medians in microseconds."""
from pathlib import Path
from statistics import median, quantiles
from collections import defaultdict
base = Path(__file__).parent
jobs = {'through_fair': (64,78064,4), 'main': (327,1748415,10)}
mac = {}
for line in (base/'mac.tsv').read_text().splitlines():
    r, job, answer, ns = line.split()
    k = job,int(r)
    assert int(answer) == jobs[job][0] and int(ns)>0 and k not in mac
    mac[k] = int(ns)/1000
assert len(mac)==194
import sys
tables = base / (sys.argv[1] if len(sys.argv)>1 else '.')
times = defaultdict(list)
counts = {}
for series in ('limb','repeat'):
    seen = set()
    for line in (tables/(series+'.tsv')).read_text().splitlines():
        r, job, mode, reset, idx, *v = line.split()
        r,reset,idx = map(int,(r,reset,idx))
        assert r in range(49) and reset==2-r%2 and idx in range(4)
        assert job in jobs and mode in ('stock','off','on')
        k = r,job,mode,idx
        assert k not in seen
        seen.add(k)
        v = list(map(int,v))
        (hz, ticks, reductions, gc, dispatches, sites, native, words, paused,
         resumed, entries, returns, cont, arms, batches, direct) = v
        assert 23900000 < hz < 24100000 and ticks>0 and 0<native<=reductions
        assert (reductions,gc) == jobs[job][1:] and paused == resumed
        phase = 'cold' if idx==0 else 'reset' if idx==reset else 'warm'
        warm = phase=='warm'
        linked = mode=='on' and job=='through_fair'
        assert direct == ((919 if warm else 862) if linked else 0)
        assert counts.setdefault((job,warm,linked),v[2:]) == v[2:]
        if r:
            times[series,r,job,phase,mode].append(ticks*1e6/hz)
    assert len(seen)==1176
for job in jobs:
    ref = median(mac[job,r] for r in range(1,97))
    print(job, 'OTP median',round(ref,3))
    for phase in ('cold','reset','warm'):
        for label, experiments in [('first',['limb']), ('second',['repeat']), ('pooled',['limb','repeat'])]:
            def values(mode):
                return [median(times[s,r,job,phase,mode]) for s in experiments for r in range(1,49)]
            stock,off,on = map(values, ('stock','off','on'))
            a,b,c = map(median,(stock,off,on))
            diffs = [x-y for x,y in zip(off,on)]
            q = quantiles(diffs,n=4,method='inclusive')
            print(f'{phase:5} {label:6} stock/off/on {a:7.2f} {b:7.2f} {c:7.2f} '
                  f'paired {median(diffs):6.2f} [{q[0]:.1f},{q[2]:.1f}] '
                  f'wins {sum(x>0 for x in diffs)}/{len(diffs)} '
                  f'saved {100*(1-c/b):5.2f}% speedup {b/c:.3f}x '
                  f'vs OTP {b/ref:.2f}->{c/ref:.2f}x gap closed {100*(b-c)/(b-ref):.2f}%')
for key,v in sorted(counts.items()):
    print(key, v)
