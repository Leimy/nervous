"""Usage: python3 report.py runs"""
from collections import defaultdict
from math import ceil
from pathlib import Path
from random import Random
from statistics import median
import sys

def q(v,p):
    return sorted(v)[ceil(p*len(v))-1]
def parse(p,m):
    owners={}; wakes=defaultdict(list)
    for line in p.read_text().splitlines():
        kind,*v=line.split()
        i,*v=map(int,v)
        if kind=='owner':
            start,end,batches,cpu,hz,helpers,parks,fires,totalparks=v
            assert i not in owners and batches>0 and cpu>0 and hz>0 and end>start
            assert parks==0 and totalparks>0 and helpers==(m=='timer')
            owners[i]=(start,end,batches,cpu,hz,fires)
        else:
            assert kind=='wake' and len(v)==1 and v[0]>=0
            wakes[i].append(v[0]/1000)  # microseconds late
    assert set(owners)==set(wakes)==set(range(4))
    assert min(x[1] for x in owners.values())-max(x[0] for x in owners.values())>1.4e9
    ips=cores=0
    for i,(start,end,batches,cpu,hz,fires) in owners.items():
        assert 0<fires<=len(wakes[i]) and len(wakes[i])-fires<=2
        ips+=batches*1024/((end-start)/1e9)
        cores+=cpu/hz/((end-start)/1e9)
    flat=sum(wakes.values(),[])
    return flat,dict(p95=q(flat,.95),p99=q(flat,.99),ips=ips/1e6,cores=cores)

root=Path(sys.argv[1]); rng=Random(3307)
for delay in (2,20):
    groups={};alls={}
    for m in ('base','timer'):
        groups[m]=[];alls[m]=[]
        for b in range(13):
            w,g=parse(root/f'{b}.{delay}.{m}',m)
            if b:
                groups[m].append(g);alls[m]+=w
        print(delay,m,'n',len(alls[m]),'pooled p95/p99 us',*(round(q(alls[m],p),3) for p in (.95,.99)),
              'median Miter/s',round(median(g['ips'] for g in groups[m]),4),
              'cores',round(median(g['cores'] for g in groups[m]),4))
    for k in ('p95','p99','ips'):
        change=[(100*(v[k]/u[k]-1) if k=='ips' else v[k]-u[k]) for u,v in zip(groups['base'],groups['timer'])]
        dist=[median(rng.choices(change,k=len(change))) for i in range(10000)]
        print(delay,k,'median paired change',round(median(change),4),'95% interval',*[round(q(dist,p),4) for p in (.025,.975)],
              'higher in',sum(c>0 for c in change),'of',len(change))
