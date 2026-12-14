"""M37 Forest diagnostic. Python 3, standard library. Times in microseconds."""
from pathlib import Path
from statistics import median, quantiles, mean
from collections import Counter, defaultdict
from math import ceil
from random import Random

base = Path(__file__).parent / "samples"
timing = defaultdict(list)
lat = defaultdict(Counter)
byrun = defaultdict(Counter)
conditional = defaultdict(Counter)
# Warm rows from the fixed fixtures. Ignore a varying I/O dispatch count.
expected = dict(solo=(1748415,8,1255,485), peer=(4148429,8,1256,486),
                leaf=(4148429,10,0,0))
series = ['first','second','third','control','repeat','extra']
pairs = defaultdict(dict)
for group in series:
    rows = {}
    clean = group in series[3:]
    for line in (base/group/'time.tsv').read_text().splitlines():
        r,job,*data = line.split()
        r = int(r)
        (i,hz,ticks,red,gc,dispatch,skip,events,hits,miss,nskip,waste,early,
         full,other,suffix,pause,resume,native,batch) = map(int,data)
        k = r,job,i
        assert r in range(25) and i in range(14) and job in expected and k not in rows
        assert 23900000<hz<24100000 and ticks>0 and red==expected[job][0] and pause==resume
        direction = ((i//2+i+r)%2) if i>=2 else 0
        assert skip == (direction if job!='leaf' and not clean else 0)
        assert nskip==skip*miss
        if i:
            assert (red,gc,hits,miss)==expected[job]
            if not skip and not clean and job!='leaf':
                assert (events,waste,early,full,other,suffix)==(
                    (1792,1044969,425,46,14,14) if job=='solo'
                    else (1791,1038589,427,46,13,13))
            else:
                assert waste==early==full==other==suffix==0
        label = ('plain' if clean else 'tape',job,skip)
        rows[k]=(label,hz)
        if r and i>=2:
            us = ticks*1e6/hz
            timing[label].append(us)
            pairs[group,job,r,i//2][direction]=us
    assert len(rows)==1050
    buckets = defaultdict(Counter)
    for line in (base/group/'wait.tsv').read_text().splitlines():
        r,j,i,g,t,n = line.split()
        r,i,g,t,n=map(int,(r,i,g,t,n))
        assert n>0 and t>=0 and i>=2 and g in range(4) and j in ('peer','leaf')
        key=r,j,i
        label,hz=rows[key]
        buckets[key][g]+=n
        if r:
            for tag in ('all',g):
                lat[label,tag][t]+=n
            byrun[group,r,j,i][t]+=n
            if j=='peer' and not clean:
                conditional[group,r,i//2,label[2],g][t]+=n
    assert len(buckets)==25*2*12
    for (r,j,i),b in buckets.items():
        assert sum(b.values())==(1791 if j=='peer' else 1670)
        assert b[1]+b[3]==(486 if j=='peer' else 0)

def percentile(hist,p):
    target=ceil(p*sum(hist.values()))
    for k,n in sorted(hist.items()):
        target-=n
        if target<=0:return k

rng = Random(37)
for job in expected:
    for groups in [[x] for x in series]+[series[:3]]:
        clusters=[[v[0]-v[1] for (g,j,r,i),v in pairs.items() if (g,j,r)==(x,job,t)]
                  for x in groups for t in range(1,25)]
        assert all(len(v)==6 for v in clusters)
        diffs=sum(clusters,[])
        q=quantiles(diffs,n=4,method='inclusive')
        ci=''
        if len(groups)>1:
            boot=sorted(median(sum(rng.choices(clusters,k=len(clusters)),[])) for _ in range(3000))
            ci=f' 95% cluster bootstrap [{boot[74]:.2f},{boot[2924]:.2f}]'
        print(f'{job} {groups[0] if len(groups)==1 else "pooled"}: paired median {median(diffs):.2f} us '
              f'IQR [{q[0]:.2f},{q[2]:.2f}] wins {sum(x>0 for x in diffs)}/{len(diffs)}{ci}')
for k,v in timing.items():
    print(k, 'median us', round(median(v),3))
for (k,g),h in lat.items():
    if g not in ('all',0,1,2):continue
    print(k,g,'n',sum(h.values()),'mean ticks',round(sum(t*n for t,n in h.items())/sum(h.values()),3),
          'ticks p50/95/99/99.9/max',*[percentile(h,p) for p in (.5,.95,.99,.999,1)])
for p in (.95,.99):
    diffs=[percentile(h,p)-percentile(byrun[g,r,'peer',i],p)
           for (g,r,j,i),h in byrun.items() if g in series[3:] and j=='leaf']
    print('clean p',p,'paired improvement (ticks)',median(diffs),'wins',sum(x>0 for x in diffs),len(diffs))

def avg(h):
    return sum(k*v for k,v in h.items()) / sum(h.values())

for tag in (0,1):
    clusters = [[avg(conditional[g,r,p,0,tag])-avg(conditional[g,r,p,1,tag])
                 for p in range(1,7)] for g in series[:3] for r in range(1,25)]
    # Equal numbers of observations in each paired condition.
    v=[mean(c)*1000/24 for c in clusters]
    boot=sorted(mean(rng.choices(v,k=len(v))) for _ in range(3000))
    print(f'tag {tag} saved per wait (ns): mean {mean(v):.2f}, '
          f'95% cluster bootstrap [{boot[74]:.2f},{boot[2924]:.2f}]')
for group in series[3:]:
    for j in ('leaf','peer'):
        h=Counter()
        for (g,r,job,i),v in byrun.items():
            if group==g and j==job:h.update(v)
        print(group,j,'p95/p99 ticks',percentile(h,.95),percentile(h,.99))
