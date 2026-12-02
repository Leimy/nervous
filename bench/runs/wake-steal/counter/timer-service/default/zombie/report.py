"""Audit the four-shard series. Usage: python3 report.py path/to/runs."""
from pathlib import Path
from statistics import median
from math import ceil
from random import Random
import sys

root=Path(sys.argv[1])
def quantile(xs,q):
    return sorted(xs)[ceil(len(xs)*q)-1]
def parse(d,mode,b):
    times=[]; hits={}; cpus={}; wall=None
    for line in (root/f'{b}.{d}.{mode}').read_text().splitlines():
        tag,*rest=line.split()
        a=list(map(int,rest))
        if tag=='wall':
            assert wall is None
            wall,=a
        elif tag=='cpu':
            owner,sc,shz,h,hhz,helpers,fired=a
            assert owner not in cpus and shz>0 and sc>0 and 0 < fired <= 128
            assert (helpers==1 and h>0 and hhz>0) if mode=='timer' else (helpers==h==hhz==0)
            cpus[owner]=(sc/shz*1000,h/hhz*1000 if helpers else 0,fired)
        else:
            assert tag=='wake'
            owner,due,now=a
            assert now>=due
            hits.setdefault(owner,[]).append((due-d*1000000, now))
            times.append((now-due)/1e6)
    assert wall and set(cpus)==set(hits)==set(range(4))
    events=[]
    for v in hits.values():
        assert len(v)==128 and all(v[i][1]<=v[i+1][0] for i in range(127))
        for start,end in v:
            events.extend([(start,1),(end,-1)])
    active=0; peak=0; prev=0; overlap=0
    for t,delta in sorted(events):
        if active==4:overlap+=t-prev
        active+=delta
        peak=max(active,peak);prev=t
    assert peak==4 and active==0
    sched,helper,fired=map(sum,zip(*cpus.values()))
    total=sched+helper
    return dict(wake=times,cpu=total*1000/len(times),sched=sched*1000/len(times),
                helper=helper*1000/len(times),cores=total*1e6/wall,
                rate=len(times)*1e9/wall,overlap=overlap/wall, fires=fired)

rng=Random(2411)
for d in (2,20):
    rows={m:[parse(d,m,b) for b in range(13)] for m in ('base','timer')}
    for m,group in rows.items():
        group=group[1:]
        flat=[t for g in group for t in g['wake']]
        print(d,m,'n',len(flat),'p50 p95 p99',*(round(quantile(flat,q),4) for q in (.5,.95,.99)),
              'median trial metrics', {k:round(median(g[k] for g in group),5) for k in ('cpu','sched','helper','cores','rate','overlap')},
              'fires',sum(g['fires'] for g in group))
    pairs=list(zip(rows['base'][1:],rows['timer'][1:]))
    for name,fn in [('p95 ms',lambda r:quantile(r['wake'],.95)),('p99 ms',lambda r:quantile(r['wake'],.99)),('cpu us',lambda r:r['cpu'])]:
        diff=[fn(t)-fn(b) for b,t in pairs]
        bs=[median(rng.choices(diff,k=len(diff))) for _ in range(4000)]
        print(d,name,'median paired difference',round(median(diff),4),'95% bootstrap',
              [round(quantile(bs,q),4) for q in (.025,.975)],'lower',sum(x<0 for x in diff),'of',len(diff))
