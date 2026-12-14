"""Validate the AMD64 fallback trials and summarize in microseconds."""
from pathlib import Path
from statistics import median
from collections import defaultdict, Counter
from random import Random
import hashlib, re

def reference(k):
    rows=[]
    seed=37
    for y in range(48):
        row=''
        while len(row)<256:
            seed=(251*seed+17)%65521
            length=1+seed%24 if k=='mixed' else int(k)
            row+=('#' if not row or row[-1]=='.' else '.')*length
        rows.extend((row[:256],row[:256].translate(str.maketrans('#.','.#'))))
    data=''.join(row+'\n' for row in rows).encode()
    assert data.count(b'#')==12288
    runs=[(y,m.start(),len(m[0])) for y,row in enumerate(rows) for m in re.finditer('#+',row)]
    return sum((256*y+x+1)*n+1 for y,x,n in runs),len(runs),hashlib.sha1(data).hexdigest()

base=Path(__file__).parent/'samples'
jobs=['1','4','8','16','32','64','128','mixed']
ref={k:reference(k) for k in jobs}
ref.update(main=(327,),part2=(1242,),through=(64,))
jobs+=['main','part2','through']
for k,v in ref.items(): print(k,*v)
time=defaultdict(list)
counts=defaultdict(Counter)
reductions={}
for experiment in ('first','second'):
    seen=set()
    for line in (base/(experiment+'.tsv')).read_text().splitlines():
        r,k,*v=line.split()
        r=int(r)
        (on,reset,want,i,hz,ticks,cost,gc,dispatch,sites,native,words,paused,resumed,
         entries,returned,cont,arms,batches,direct,links,retries)=map(int,v)
        key=r,k,on,i
        assert r in range(49) and on in (0,1) and i in range(4) and key not in seen
        seen.add(key)
        assert reset==(1 if r%4 in (1,2) else 2) and want==ref[k][0]
        assert hz==1000000000 and ticks>0 and reductions.setdefault(k,cost)==cost
        assert paused==resumed and 0<native<=cost and gc>0 and dispatch>0
        assert direct==links==retries==0
        phase='cold' if i==0 else 'reset' if i==reset else 'warm'
        counts[k,phase,on][gc,sites,native,words,entries,returned,cont,arms]+=1
        if r:time[k,experiment,r,phase,on].append(ticks*1e6/hz)
    assert len(seen)==49*len(jobs)*2*4

rng=Random(37)
for k in jobs:
    for phase in ('warm','cold','reset'):
        pairs=[]
        for e in ('first','second'):
            for r in range(1,49):
                vals=[time[k,e,r,phase,on] for on in (0,1)]
                assert all(len(t)==(2 if phase=='warm' else 1) for t in vals)
                pairs.append(tuple(map(median,vals)))
        # Native and interpreter shares can vary slightly with a dispatch.
        # Compare all invariant counters, report every variation, keep all rows.
        fixed=set()
        for mode in (0,1):
            c=counts[k,phase,mode]
            for values in c:
                fixed.add(values[:2]+values[3:])
            if len(c)>1: print("native variation",k,phase,mode,c)
        assert len(fixed)==1
        assert counts[k,phase,0].most_common(1)[0][0]==counts[k,phase,1].most_common(1)[0][0]
        off,on=map(median,zip(*pairs))
        diffs=[a-b for a,b in pairs]
        boot=sorted(median(rng.choices(diffs,k=96)) for _ in range(3000))
        print(f'{k:5} {phase:5} {off:.2f} -> {on:.2f} us, {off/on:.3f}x, saved {100*(1-on/off):.1f}%, '
              f'wins {sum(d>0 for d in diffs)}/96, paired {median(diffs):.2f} '
              f'CI [{boot[74]:.2f}, {boot[2924]:.2f}], series {median(diffs[:48]):.1f}/{median(diffs[48:]):.1f}, '
              f'cost {reductions[k]}, gc/sites/native/words/frames {counts[k,phase,1].most_common(1)[0][0]}')

assert (reductions["through"],reductions["main"],reductions["part2"])==(78064,1748415,33927482)

cold={}
for line in (base/'cold.tsv').read_text().splitlines():
    r,k,m,ns,red,sites,batch=line.split()
    r,m,ns,red,sites,batch=map(int,(r,m,ns,red,sites,batch))
    assert r in range(65) and m in (0,1) and red==reductions[k]
    assert ns>0 and sites>0 and batch>0 and (r,k,m) not in cold
    cold[r,k,m]=ns/1000
assert len(cold)==65*len(jobs)*2
for k in jobs:
    x,y=([cold[r,k,m] for r in range(1,65)] for m in (0,1))
    diffs=[a-b for a,b in zip(x,y)]
    boot=sorted(median(rng.choices(diffs,k=64)) for _ in range(3000))
    print(f'{k:5} once  {median(x):.2f} -> {median(y):.2f} us, saved {100*(1-median(y)/median(x)):.2f}%, '
          f'wins {sum(d>0 for d in diffs)}/64, paired {median(diffs):.2f} CI [{boot[74]:.2f},{boot[2924]:.2f}]')
