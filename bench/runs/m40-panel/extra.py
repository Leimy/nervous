from pathlib import Path
from statistics import mean,median as med
from collections import defaultdict
import gzip
root=Path(__file__).parent/'saved'
rows=defaultdict(dict)
for line in (root/'ref').read_text().splitlines():
    r,i,hz,t,red,gc=map(int,line.split())
    assert red==262785 and gc==26
    if i>=20:rows[r][i]=t*1e6/hz
assert len(rows)==24 and all(len(x)==4 for x in rows.values())
print('M39 exact timer warm', med([mean(x.values()) for x in rows.values()]))
events={}
stats={}
v=defaultdict(dict)
for line in gzip.open(root/'extra.gz','rt'):
    r,mode,*z=line.split()
    cap,i,hz,whole,empty,red,gc,*x=map(int,z)
    if i<16:continue
    assert red==262785 and len(x)==41
    assert (gc,x[28:])==stats.setdefault(cap,(gc,x[28:]))
    assert x[:28:2]==events.setdefault((mode,cap),x[:28:2])
    times=[]
    for j,(n,t) in enumerate(zip(x[:28:2],x[1:28:2])):
        k=8 if mode in ['calls','body'] and j!=2 else 1
        times.append((t-(n+k-1-((-i)%k))//k*empty/10000)*1e6/hz*k)
    v[mode,cap,int(r)][i]=times
assert len(v)==24*20 and all(len(s)==8 for s in v.values())
def series(cap,m='base',a=2,b=3):
    return [mean(sum(x[a:b]) for x in v[m,cap,r].values()) for r in range(1,25)]
for cap in sorted(stats):
    gc,x=stats[cap]
    t=med(series(cap))
    delta=[b-a for a,b in zip(series(cap),series(min(stats)))]
    print('cap',cap,'worker',round(t,2),'wins',sum(d>0 for d in delta),'save',round(med(delta),2),'gc',gc,'vm',262785-x[1],'native words',x[2],'direct',x[9])
    if ('gc',cap) in events:
        g=med(series(cap,'gc',3,4))
        gaps=med(series(cap,'gc',1,2))
        incl=med(series(cap,'calls',3,9))
        gen=med(series(cap,'body',3,5))
        print(' gc, scheduling, jit incl, generated, residual',*[round(n,2) for n in (g,gaps-g,incl,gen,t-gaps-incl)],'ops',events['ops',cap][3:10])
