from collections import defaultdict
from pathlib import Path
from math import ceil
import sys
data=defaultdict(list)
for line in Path(sys.argv[1]).read_text().splitlines():
    b,d,i,t=map(int,line.split())
    data[b,d,i].append(t)
assert set(data)=={(b,d,i) for b in range(13) for d in [2,20] for i in range(1,5)}
assert all(len(a)==128 for a in data.values())
for d in (2,20):
    v=sorted(t for (b,delay,i),a in data.items() if delay==d and b for t in a)
    print(d, len(v), 'p95/p99 ms late', *(round(v[ceil(len(v)*q)-1]/1e6,4) for q in (.95,.99)))
