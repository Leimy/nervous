"""Run on a host copy with python3 report.py [saved]."""
from pathlib import Path
from statistics import median, mean
import sys
root = Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent/'saved'
def rows(name):
    for line in (root/name).read_text().splitlines():
        yield line.split()
ref = {(k,b): list(map(int,v)) for k,b,*v in rows('reference')}
jobs = 'hill air air2 soft soft2 fog fog2 mixed hist through both reverse'.split()
assert len(ref)==3*len(jobs)
counts = {}
times = {}
gc_ranges={}
for file in ['times','pairs','limit']:
    for k,*v in rows(file):
        r,on,n,hz,ticks,red,gc,disp,loop,batches,work,paused,resumed,avl,desc = map(int,v)
        assert k in jobs and on in (0,1) and 23900000<hz<24100000 and ticks>0
        assert red==ref[k,'tree/nervous'][0] and paused==resumed and work>0
        if n==0:
            baseline=ref[k,('stock','shared')[on]]
            assert baseline[0]==red and baseline[2:]==[loop,batches,work,avl,desc]
        gc_ranges.setdefault((k,on,n),set()).add(gc)
        c = loop,avl,batches,work,desc
        assert counts.setdefault((k,on,n),c)==c
        t=times.setdefault((k,r,on,file=='limit'),[])
        assert n==len(t)
        t.append(ticks*1000/hz)
def q(xs,p):
    s=sorted(xs)
    x=(len(s)-1)*p
    i=int(x)
    return s[i]+(s[i+1]-s[i])*(x-i)
for phase,limit in [('cold',False),('warm',False),('cold',True),('warm',True)]:
    print('Five-block cap vs full arena' if limit else 'Separate segments vs arena')
    print(phase,'ms | old | arena | median paired throughput % | Q1 Q3 | wins | old loop+AVL | arena loop+AVL | arena descents')
    for k in ('both reverse mixed hist through fog fog2'.split() if limit else jobs):
        reps,nt=(10,3) if k in ('both','reverse') else (16,2 if k in ('soft','soft2') else 4 if k in ('air','air2','hill') else 8)
        if limit: reps=12
        pairs=[]
        for r in range(1,reps+1):
            a,b=[times[k,r,on,limit] for on in (0,1)]
            assert len(a)==len(b)==nt
            pairs.append((a[0],b[0]) if phase=='cold' else (mean(a[1:]),mean(b[1:])))
        deltas=[100*(x/y-1) for x,y in pairs]
        x,y=map(median,zip(*pairs))
        n=0 if phase=='cold' else nt-1
        sites=[]
        for on in [0,1]:
            c=counts[k,on,n]
            if phase=='warm' and any(counts[k,on,i]!=c for i in range(1,nt)):
                print('varying counters',k,on,[counts[k,on,i] for i in range(1,nt)])
            sites.append('%d+%d'%c[:2])
        print(f'{k:9s} {x:9.4f} {y:9.4f} {median(deltas):7.2f} {q(deltas,.25):7.2f} {q(deltas,.75):7.2f}',
              f'{sum(d>0 for d in deltas):2d}/{reps}', *sites, c[4])
print('Timed trials',sum(map(len,times.values())))

for key,rng in gc_ranges.items():
    if len(rng)>1: print('Collection variation',key,sorted(rng))
assert sum(map(len,times.values()))==3016
for k in jobs:
    if k in ('mixed','hist','both','reverse'): continue
    for name,on,n in counts:
        if name==k: assert counts[k,0,n]==counts[k,1,n]
assert (root/'ref.both').read_text()==(root/'ref.reverse').read_text()=="${327, 1242}\n"
assert '4480 nested grants with moving GC' in (root/'jit.log').read_text()
# Independent raster oracle, including the column histogram.
from collections import Counter
from itertools import groupby
s,checksum,col=37,0,Counter()
for y in range(0,96,2):
    line=[]
    on=1
    while len(line)<256:
        s=(251*s+17)%65521
        line.extend([on]*(1+s%24))
        on=1-on
    for z in range(2):
        x=0
        for ink,group in groupby(line[:256]):
            length=len(list(group))
            if ink!=z:
                checksum+=((y+z)*256+x+1)*length+1
                col[x]+=length
            x+=length
assert (root/'ref.hist').read_text().strip()=='${%d, %d}'%(checksum,sum(x*x for x in col.values()))
life={(k,m,kind,int(n)):list(map(int,v)) for k,m,kind,n,*v in rows('life')}
assert len(life)==72
for k in ('hill','air','hist'):
    for m in ('12','13'):
        for n in range(4):
            hz,ticks,red,gc,disp,l,b,w,p,r,a,d=life[k,m,'row',n]
            live,top=life[k,m,'arena',2*n]
            after,used=life[k,m,'arena',2*n+1]
            assert red==ref[k,'tree/nervous'][0] and gc and p==r
            assert (b>0)==(n!=1 or m=='13') and (d>0)==(n!=1 or m=='12')
            assert live==l+a and 0<top<=98304 and top%64==0
            if n<2: assert (after,used)==(a if m=='12' else l,top)
            else: assert (after,used)==(0,0)
        assert life[k,m,'arena',0]==life[k,m,'arena',6]
print('Both release orders, surviving native work, republish, detach and restart passed.')
# Additional paired processes for the shortest job.
tiny={}
for k,*v in rows('tiny'):
    r,on,n,hz,ticks,red,gc,disp,loop,batches,work,paused,resumed,avl,desc = map(int,v)
    assert k=='through' and red==78064 and paused==resumed and 23900000<hz<24100000 and ticks>0
    assert counts[k,on,min(n,7)]==(loop,avl,batches,work,desc)
    t=tiny.setdefault((r,on),[])
    assert n==len(t)
    t.append(ticks*1e6/hz)
assert len(tiny)==128 and all(len(t)==32 for t in tiny.values())
a,b=[[mean(tiny[r,on][1:]) for r in range(1,65)] for on in [0,1]]
diff=[100*(x/y-1) for x,y in zip(a,b)]
print('through warm repeat us, paired %, Q1 Q3, wins / 64',
      *(round(v,3) for v in [median(a),median(b),median(diff),q(diff,.25),q(diff,.75)]),sum(d>0 for d in diff))
