from pathlib import Path
from statistics import median
from random import Random
import re
def audit(path,arms,n):
    rows={}
    for line in Path(path).read_text().splitlines():
        b,a,tag,wall,gc,ex,*_=line.split()
        key=int(b),a
        assert key not in rows and tag=='measure' and int(wall)>0
        cols=int(re.search(r'stats: GC (\d+) collections, 0 failed',line)[1])
        assert cols==(11904 if a in {'full','stub','tuple','profile'} else 0)
        rows[key]=(int(wall)/1e6,int(gc)/1e6)
    assert set(rows)=={(b,a) for b in range(n+1) for a in arms}
    return rows
def describe(rows,n,arms,contrasts):
    rng=Random(1901)
    for a in arms:
        print(a,'wall/collector ms',*(round(median(rows[b,a][j] for b in range(1,n+1)),3) for j in (0,1)))
    for a,c in contrasts:
        v=[rows[b,a][0]-rows[b,c][0] for b in range(1,n+1)]
        boot=sorted(median(rng.choices(v,k=n)) for _ in range(10000))
        print(a,c,'paired saving ms',round(median(v),3),'95% pair-bootstrap interval',round(boot[249],3),round(boot[9749],3),'wins',sum(x>0 for x in v),'/',n)
arms=['full','stub','tuple','staged','outer','profile','room','scalar']
describe(audit('trials',arms,16),16,arms,[('full','stub'),('stub','tuple'),('tuple','staged'),('staged','outer'),('full','room'),('full','scalar')])
arms=['full','scalar','inline']
describe(audit('cross.trials',arms,12),12,arms,[('full','scalar'),('scalar','inline'),('full','inline')])
