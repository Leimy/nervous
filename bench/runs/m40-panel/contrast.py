from pathlib import Path
from collections import defaultdict,Counter
from statistics import median as med, mean
import gzip
root=Path(__file__).parent/'saved'
ref=defaultdict(list)
for l in (root/'otp').read_text().splitlines():
    r,j,a,t=l.split()
    assert j=='panel_short' and a=='5654160'
    ref[r].append(int(t)/1000)
assert len(ref)==12 and all(len(x)==24 for x in ref.values())
print('mac warm',med([mean(x[-4:]) for x in ref.values()]))
for x in (0,400,800,6400):
    ops=Counter()
    fns=Counter()
    choices=Counter()
    miss=Counter()
    for l in (root/f'trace.{x}').read_text().splitlines():
        k,f,*a,n=l.split()
        n=int(n)
        if k=='pc':
            ops[a[1]]+=n
            fns[f]+=n
        elif k=='choice':
            if a[0]=='0': choices[f]+=n
        elif k=='gate':
            linked,post,room,stuck,commits,short=map(int,a)
            if linked and stuck:miss['short' if short else 'room' if room<6 else 'other']+=n
    print('request',x,'slow',sum(ops.values()),'moves',ops['move'],'process',fns['process'],'chain',dict(choices),'linked misses',dict(miss))
d=defaultdict(list)
stats={}
for line in gzip.open(root/'contrastrows.gz','rt'):
    r,m,i,hz,whole,empty,red,gc,*x=map(int,line.split())
    assert red==262785 and gc==26 and len(x)==41
    if i<16:continue
    assert x[28:]==stats.setdefault(i,x[28:]),(i,m,x[28:],stats[i])
    d[r,m].append((x[5]-empty/10000)*1e6/hz)
assert len(d)==48*6 and all(len(x)==8 for x in d.values())
for m,n in [(0,1),(2,3),(4,5)]:
    a,b=([mean(d[r,j]) for r in range(1,49)] for j in (m,n))
    delta=sorted(y-x for x,y in zip(a,b))
    print(m,n,'us',round(med(a),2),round(med(b),2),'paired change',round(med(delta),2),'interval',round(delta[16],2),round(delta[-17],2),'faster',sum(v<0 for v in delta))
