"""Validate M39 samples, then summarize paired warm throughput and peer wait."""
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median
import gzip
import math
import sys


def percentile(hist):
    rank = math.ceil(.99 * sum(hist.values()))
    for ticks, count in sorted(hist.items()):
        rank -= count
        if rank <= 0:
            assert ticks < 4096
            return ticks
    raise ValueError('missing waits')


def change(old, new):
    gains = sorted((x/y-1)*100 for x,y in zip(old, new))
    n = len(gains)
    k = 0
    while 2*sum(math.comb(n,i) for i in range(k+1)) <= .05*2**n:
        k += 1
    return '%+.2f%% [%+.2f,%+.2f] %d/%d' % (
        median(gains), gains[k], gains[-k-1], sum(x>0 for x in gains), n)


def report(root, filename='runs.gz', rounds=12):
    checks = (root/'checks').read_text()
    arm = 'limb arm64' in checks
    assert arm or 'zombie amd64' in checks
    assert checks.count('all nervous regression suites passed') == 2
    assert 'jit-ok' in checks and 'suites-ok' in checks
    assert checks.count('selector thresholds') == 2
    normalized = defaultdict(set)
    for row in (root/'waits').read_text().splitlines():
        job, build, child, red, waits, cost = row.split()
        assert int(red)-3*int(waits)==int(cost)
        normalized[job].add(int(cost))
    assert len(normalized)==2 and all(len(x)==1 for x in normalized.values())
    refs = {}
    results = defaultdict(dict)
    pooled = defaultdict(Counter)
    maxcharge = 0
    for line in gzip.open(root/filename,'rt'):
        op,*x = line.split()
        if op=='ref':
            job, val, cost = x
            refs[job] = val, int(cost)
        elif op=='run':
            job, r, child, version = x
            key = job, child, version
            t, gc, sizes, hist = [], [], [], Counter()
            h = total = None
        elif op=='t':
            i,hz,ticks,wall,red,n,dispatch,sites,native,direct,saves,suffix = map(int,x)
            assert i==len(t)
            assert 23900000<=hz<=24100000 if arm else hz==1000000000
            if not arm:
                assert direct==saves==suffix==0
            if child=='0':
                assert saves==suffix==0
            delta = red-refs[job][1]
            assert delta==0 or (job in normalized and delta%3==0), (key,delta)
            t.append(ticks*1e6/hz)
            gc.append(n)
        elif op=='m':
            assert int(x[0])==0
            sizes.append(int(x[-1]))
        elif op=='h':
            h = int(x[0])
        elif op=='gap':
            g,ticks,n = map(int,x)
            hist[ticks]+=n
        elif op=='total':
            total,_,_,charge,_ = map(int,x)
            maxcharge = max(maxcharge,charge)
            assert total==sum(hist.values()) and charge<=1001
        elif op=='ans':
            assert x==[refs[job][0],'24','0'],(key,x)
            assert len(t)==len(sizes)==24 and h is not None
            assert int(r) not in results[key]
            peer = job.startswith('peer_')
            assert bool(total)==peer
            if peer:
                pooled[key].update(hist)
            results[key][int(r)] = (sum(t[-4:])/4, median(gc[-4:]), max(sizes[-4:]),
                                    h, t[0], percentile(hist) if peer else 0, direct, saves)
        else:
            raise ValueError(line)
    modes='01' if arm else '0'
    assert len(results)==len(refs)*2*len(modes)
    assert all(set(v)==set(range(1,rounds+1)) for v in results.values())
    print(root.name,filename,'before/current, time in us')
    print('job child warm GC largest_words break_growth_bytes cold direct saved throughput interval wins')
    for job in refs:
        for child in modes:
            keys = [(job,child,v) for v in ('base','current')]
            def series(k):
                return [[results[key][i][k] for i in range(1,rounds+1)] for key in keys]
            def show(k):
                return '/'.join('%g'%round(median(xs),2) for xs in series(k))
            print(job,child,end=' ')
            if job.startswith('peer_'):
                tick = 1/24 if arm else .05
                print('p99','/'.join('%.3f'%(percentile(pooled[k])*tick) for k in keys),
                      'median_launch_ticks',show(5),'gaps',
                      '/'.join(str(sum(pooled[k].values())) for k in keys),'GC',show(1))
                continue
            print(*(show(i) for i in (0,1,2,3,4,6,7)),change(*series(0)))
    print('Max peer charge',maxcharge,'service work',dict(normalized))
    return refs


if __name__=='__main__':
    folder=Path(sys.argv[1] if len(sys.argv)>1 else 'saved')
    a,b=folder/'limb',folder/'zombie'
    for f in ('source','inputs'):
        assert (a/f).read_bytes()==(b/f).read_bytes(),f
    if not __debug__:
        sys.exit("Run with Python assertions enabled")
    left, right = report(a), report(b)
    assert left == right
    if (b/'repeat.gz').exists():
        report(b,'repeat.gz',24)
