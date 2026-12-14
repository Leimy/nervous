"""Verify the M37 series and compute per-round figures in microseconds."""
from pathlib import Path
from statistics import median as med, quantiles

import sys
series = sys.argv[1] if len(sys.argv)>1 else 'paired'
assert series in ('paired','sparse')
folder = Path(__file__).parent / (sys.argv[2] if len(sys.argv)>2 else '.')
data = {}
jobs = ('through_fair', 'main')
for line in (folder / (series + '.tsv')).read_text().splitlines():
    r, job, mode, reset, index, *v = line.split()
    r, mode, reset, index = map(int, (r, mode, reset, index))
    v = list(map(int, v))
    assert len(v) == 45 and job in jobs and reset in (1, 2)
    hz, wall, empty, red, gc = v[:5]
    assert 23900000 < hz < 24100000 and wall > 0
    phase = 'cold' if not index else 'reset' if index == reset else 'warm'
    counts, ticks = v[5:33:2], v[6:33:2]
    sites, native, words, pauses, resumes, entered, returned, continued, arms, batches, chain, suspended = v[33:]
    assert 0 < native < red and pauses == resumes and not chain and not suspended
    assert (red, gc, sites) == ((78064, 4, 2) if job == 'through_fair' else (1748415, 10, 5))
    if mode == 1:
        assert counts[4] == gc + (job == 'through_fair')
        assert counts[3] == (0 if phase == 'warm' else sites)
        assert (sum(counts[:3]) == 0) == (phase == 'warm')
    if mode in (6, 7):
        assert counts[13] > 0
    key = (job, r, mode, index)
    assert key not in data
    assert index in range(4) and mode in range(8) and r in range(41)
    assert reset == 2-r%2
    if mode == 4:
        assert counts[9] == 0
    if mode == 2 and job == 'through_fair':
        assert counts[5] == counts[10] == 1001
    # The sparse C timers accumulate 8 times the selected elapsed ticks.
    # Correct the number of empty timestamp pairs the same way.
    timed = counts.copy()
    if series == 'sparse' and 2 <= mode <= 5:
        for i in range(5,13):
            timed[i] = 8*((counts[i]+7-((-r)%8))//8)
    data[key] = (phase, wall * 1e6/hz, counts,
                 [(t - (empty/10000 if i != 13 else 0)*n)*1e6/hz
                  for i, (t, n) in enumerate(zip(ticks, timed))], v[33:], empty/10000*1e9/hz)

assert len(data) == 41*8*2*4
for job in jobs:
    print(job)
    baseline = {}
    for phase in ('cold', 'reset', 'warm'):
        rows = []
        for r in range(41):
            probes = []
            for m in range(8):
                samples = [data[job,r,m,i] for i in range(4) if data[job,r,m,i][0] == phase]
                assert len(samples) == (2 if phase == 'warm' else 1)
                for sample in samples:
                    assert baseline.setdefault(phase == 'warm',sample[4]) == sample[4]
                probes.append([med(x[1] for x in samples)] +
                              [med(x[3][k] for x in samples) for k in range(14)])
            if not r:
                continue
            p, c, f, w, l, a, n, z = probes
            # The frame probe surrounds the chain eligibility attempt. Subtract it.
            comp = sum(c[1:4])
            frames = f[6]+f[11]-f[3]
            leaf = l[9]+l[10]
            boundary = w[7]+w[8]-w[1]-w[2]-leaf
            native_alloc = n[14]-z[14]
            rows.append(dict(wall=p[0], compile=comp, publish=c[4], gc=c[5],
                             frames=frames, combined=frames+boundary, push=f[6]-f[3], pop=f[11],
                             leaf=leaf, crossing=boundary, allocC=a[12], binary=a[13],
                             allocJ=native_alloc, alloc=a[12]+a[13]+native_alloc,
                             native_raw=n[14], blank=z[14],
                             **{f'wall{m}':s[0] for m,s in enumerate(probes)}))
        print(phase)
        for key in rows[0]:
            # Sparse enclosing timers can miss or over-count nested
            # compilations. Only compare these scopes on warmed sites.
            if series == 'sparse' and phase != 'warm' and key in (
                    'frames','combined','push','crossing'):
                continue
            vals = [x[key] for x in rows]
            lo,_,hi = quantiles(vals, n=4, method='inclusive')
            print(f'  {key:<10} {med(vals):7.2f}  [{lo:.2f}, {hi:.2f}]')
        if phase == 'cold':
            cold = rows
        if phase == 'reset':
            resetrows = rows
        if phase == 'warm':
            for name, x in [('first',cold), ('reset',resetrows)]:
                diff = [i['wall']-j['wall'] for i,j in zip(x,rows)]
                print(name, 'minus warm', round(med(diff),2), sum(d>0 for d in diff), 'wins')
    print(baseline)

stock = {}
for line in (folder / (series+'-stock.tsv')).read_text().splitlines():
    r, job, m, i, ns, red = line.split()
    assert m == 'm36' and i == '0' and int(red) == (78064 if job == jobs[0] else 1748415)
    assert (job,int(r)) not in stock
    stock[job,int(r)] = int(ns)/1000
assert len(stock) == 82
for job in jobs:
    print(job, "stock median us", med(stock[job,r] for r in range(1,41)))
