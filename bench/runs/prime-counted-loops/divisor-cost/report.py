from pathlib import Path
from statistics import median
import random,re
N=9775484
def read(name,arms,blocks):
    table={}
    metrics={}
    for line in Path(name).read_text().splitlines():
        b,a,*fields=line.split()
        key=int(b),a
        assert key not in table
        if a in ('real','oracle'):
            table[key]=int(fields[0])/4e6
            continue
        assert fields[0]=='measure' and fields[2:4]==['0','0']
        table[key]=int(fields[1])/1e6
        metrics[key]=tuple(map(int,re.search(r'dispatches (\d+), reductions (\d+)',line).groups()))
        assert re.search('stats: GC [0-9]+ collections, 0 failed',line)
    assert set(table)=={(b,a) for b in range(blocks+1) for a in arms.split()}
    for b in range(blocks+1):
        for a,c in [('remainder','difference'),('extra_rem','extra_sub')]:
            if (b,a) in metrics: assert metrics[b,a]==metrics[b,c]
        if (b,'skip') in metrics:
            assert metrics[b,'remainder'][1]-metrics[b,'skip'][1]==4*N
        if (b,'extra_rem') in metrics:
            assert metrics[b,'extra_rem'][1]-metrics[b,'full'][1]==8*N
    for a in arms.split():
        print(a,'median ms',round(median(table[i,a] for i in range(1,blocks+1)),3))
    return {a:[table[i,a] for i in range(1,blocks+1)] for a in arms.split()}
def diff(table,a,c,reps=1):
    ds=[(x-y)/reps for x,y in zip(table[a],table[c])]
    r=random.Random(9281)
    bs=sorted(median(r.choices(ds,k=len(ds))) for _ in range(10000))
    print(f'{a} minus {c}, normalized ms: {median(ds):.3f} [{bs[249]:.3f}, {bs[9749]:.3f}]; {sum(d>0 for d in ds)}/{len(ds)} positive')
t=read('trials','full direct order stub remainder difference real oracle',16)
for a,c in [('full','stub'),('full','direct'),('direct','order'),('full','order'),('real','oracle')]: diff(t,a,c)
diff(t,'remainder','difference',4)
t=read('dose.trials','full direct immediate order extra_rem extra_sub',12)
for a,c in [('full','direct'),('direct','immediate'),('immediate','order'),('full','order')]:diff(t,a,c)
for a,c in [('extra_rem','full'),('extra_sub','full'),('extra_rem','extra_sub')]:diff(t,a,c,8)
t=read('skip.trials','remainder difference skip',12)
for a,c in [('remainder','difference'),('difference','skip'),('remainder','skip')]:diff(t,a,c,4)
