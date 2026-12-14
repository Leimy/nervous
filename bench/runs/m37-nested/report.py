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
counts = defaultdict(list)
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
         resumed, entries, returns, cont, arms, batches, direct, nested, retries) = v
        assert 23900000 < hz < 24100000 and ticks>0 and 0<native<=reductions
        isgrid = job=='main' and mode=='on'
        assert reductions == jobs[job][1] and paused == resumed
        assert gc == (8 if isgrid else jobs[job][2])
        phase = 'cold' if idx==0 else 'reset' if idx==reset else 'warm'
        warm = phase=='warm'
        leaf = job=='through_fair' and mode!='stock'
        assert direct == ((919 if warm else 862) if leaf else nested)
        assert (nested,retries) == (((1255,485) if warm else (1239,481)) if isgrid else (0,0))
        key = job,warm,leaf or isgrid
        # An I/O wake may split a dispatch. Preserve these samples and
        # report every observed combination of dispatches, pauses and batches.
        invariant = reductions,gc,sites,native,words,entries,returns,cont,arms,direct,nested,retries
        if counts[key]:
            assert counts[key][0][0] == invariant
        counts[key].append((invariant,dispatches,paused,batches))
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
            print(f'{phase:5} {label:6} stock/leaf/nested {a:7.2f} {b:7.2f} {c:7.2f} '
                  f'paired {median(diffs):6.2f} [{q[0]:.1f},{q[2]:.1f}] '
                  f'wins {sum(x>0 for x in diffs)}/{len(diffs)} '
                  f'saved {100*(1-c/b):5.2f}% speedup {b/c:.3f}x '
                  f'vs OTP {b/ref:.2f}->{c/ref:.2f}x gap closed {100*(b-c)/(b-ref):.2f}% vs stock {100*(a-c)/(a-ref):.2f}%')
for key,v in sorted(counts.items()):
    from collections import Counter
    print(key, v[0][0], Counter(x[1:] for x in v))
