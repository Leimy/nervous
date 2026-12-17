from pathlib import Path
from collections import defaultdict
from statistics import mean,median as med
import gzip
root=Path(__file__).parent/'saved'
data=defaultdict(dict)
stats={}
events={}
for line in gzip.open(root/'rows.gz','rt'):
    r,m,i,hz,whole,empty,red,gc,*x=map(int,line.split())
    assert red==262785 and len(x)==41 and 23900000<hz<24100000
    if i<16: continue
    assert gc==(0 if m==7 else 26)
    assert x[28:]==stats.setdefault(m==7,x[28:])
    assert (events.setdefault(m,x[:28:2])==x[:28:2])
    v=[]
    for j,(n,t) in enumerate(zip(x[:28:2],x[1:28:2])):
        k=8 if m>=12 and j!=2 else 1
        cnt=(n+k-1-((-i)%k))//k
        v.append(None if m==8 and j!=2 else (t-cnt*empty/10000)*1e6/hz*k)
    data[m,r][i]=v
assert len(data)==24*16 and all(len(v)==8 for v in data.values())
def series(m,*cols):
    return [mean(sum(data[m,r][i][c] for c in cols) for i in range(16,24)) for r in range(1,25)]
def est(m,*cols):return med(series(m,*cols))
print(stats)
print('Mode, worker us, (index, event count, estimated us)')
for m in sorted(events):
    print(m,round(est(m,2),2),[(j,n,None if m==8 else round(est(m,j),3)) for j,n in enumerate(events[m]) if n and j!=2])
print('last four',med([mean(data[0,r][i][2] for i in range(20,24)) for r in range(1,25)]))
print('first and second half',*[med(series(0,2)[k:k+12]) for k in (0,12)])
print('paired big',med([a-b for a,b in zip(series(0,2),series(7,2))]))
for bias in [0,10]:
    total=est(0,2)
    gc=est(1,3)
    sched=est(1,1)-gc
    gateway=est(2+bias,3,4,5,6,7,8)
    gen=est(3+bias,3,4)
    frames=est(4+bias,3,4,5,6)
    alloc=est(5+bias,3,4)
    prep=est(5+bias,5)
    print('dense' if not bias else 'sparse','total, gc, sched, generated, gateway excl generated, frame, alloc, prepare, rest')
    print(*(round(x,2) for x in (total,gc,sched,gen,gateway-gen,frames,alloc,prep,total-gc-sched-gateway-frames-alloc-prep)))
    print('reg copies',est(6+bias,3,4,5,6))
