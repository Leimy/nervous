"""Validate the integrated JIT trials and summarize in microseconds."""
from pathlib import Path
from statistics import median
from collections import defaultdict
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
counts=defaultdict(set)
reductions={}
for experiment in ('limb','repeat'):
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
        assert 23900000<hz<24100000 and ticks>0 and reductions.setdefault(k,cost)==cost
        assert paused==resumed and 0<native<=cost and gc>0 and dispatch>0
        if k=='through':
            assert direct==((862 if i==0 or i==reset else 919) if on else 0)
            assert links==retries==0
        else:
            assert direct==links and bool(links+retries)==bool(on and k!='part2')
        assert (links>0)==(on and k not in ('32','64','128','part2','through'))
        phase='cold' if i==0 else 'reset' if i==reset else 'warm'
        counts[k,phase,on].add((gc,direct,retries))
        if r:time[k,experiment,r,phase,on].append(ticks*1e6/hz)
    assert len(seen)==49*len(jobs)*2*4

rng=Random(37)
for k in jobs:
    for phase in ('warm','cold','reset'):
        pairs=[]
        for e in ('limb','repeat'):
            for r in range(1,49):
                vals=[time[k,e,r,phase,on] for on in (0,1)]
                assert all(len(t)==(2 if phase=='warm' else 1) for t in vals)
                pairs.append(tuple(map(median,vals)))
        off,on=map(median,zip(*pairs))
        diffs=[a-b for a,b in pairs]
        boot=sorted(median(rng.choices(diffs,k=96)) for _ in range(3000))
        print(f'{k:5} {phase:5} {off:.2f} -> {on:.2f} us, {off/on:.3f}x, saved {100*(1-on/off):.1f}%, '
              f'wins {sum(d>0 for d in diffs)}/96, paired {median(diffs):.2f} '
              f'CI [{boot[74]:.2f}, {boot[2924]:.2f}], series {median(diffs[:48]):.1f}/{median(diffs[48:]):.1f}, '
              f'cost {reductions[k]}, gc/direct/retries {counts[k,phase,0]} -> {counts[k,phase,1]}')

assert (reductions["through"],reductions["main"],reductions["part2"])==(78064,1748415,33927482)
