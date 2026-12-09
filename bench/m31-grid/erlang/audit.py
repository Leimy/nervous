"""From the report directory, audit all answers, warmups and block positions."""
from pathlib import Path
from collections import defaultdict
from statistics import median

answers = dict(pairs=865270, bounds=184875, first=13425, full=1242, parity=124999, prime=22044,
               height=184875, tagged=1242, predicate=1242)
def read(name, stages, blocks, warmups, scale):
    rows = defaultdict(dict)
    warm = defaultdict(int)
    for line in Path(name).read_text().splitlines():
        if line.startswith('OTP '):
            continue
        fields = line.split()
        b,s,ns = int(fields[0]),fields[1],int(fields[2])
        assert s in stages and int(fields[-1])==answers[s] and ns>0
        if len(fields)==6:
            assert int(fields[3])>0 and int(fields[4])>=0
            if s in ('prime','parity'):
                assert int(fields[4])==0
        if b==0:
            warm[s]+=1
        else:
            assert s not in rows[b]
            rows[b][s] = ns/scale
    assert set(rows)==set(range(1,blocks+1))
    assert warm==dict.fromkeys(stages,warmups)
    assert all(set(row)==set(stages) for row in rows.values())
    return list(rows.values())

def times(rows,k):
    return median(r[k] for r in rows)
def delta(rows,a,b):
    return median(r[b]-r[a] for r in rows)
def saving(rows,a,b):
    return median((1-r[b]/r[a])*100 for r in rows)
stages = ('pairs','bounds','first','full')
n,e = [read(side+'.trials',stages,16,16,1e6) for side in ('limb','otp')]
for rows in (n,e):
    for stage in stages:
        assert sorted(list(row).index(stage) for row in rows)==sorted(list(range(4))*4)
print('stage  limb-ms  otp-ms  ratio  gap-ms')
for k in stages:
    a,b = times(n,k),times(e,k)
    print(f'{k} {a:.3f} {b:.3f} {a/b:.2f} {a-b:.3f}')
print('adjacent stages  limb-ms  otp-ms (median within-block difference)')
for a,b in zip(stages,stages[1:]):
    print(a,b,round(delta(n,a,b),3),round(delta(e,a,b),3))
ratio=[l['full']/r['full'] for l,r in zip(n,e)]
print('full ratio medians by execution order',round(median(ratio[::2]),2),round(median(ratio[1::2]),2))
c=('prime','parity')
for side,scale in [('limb',1e6),('otp',1e3)]:
    rows=read(side+'.controls',c,24,1,scale)
    print(side, 'prime and parity ms', *(round(times(rows,k),3) for k in c))
if Path('probes').exists():
    rows=read('probes',('full','bounds','height','tagged','predicate'),10,1,1e6)
    for s in ('full','bounds','height','tagged','predicate'):
        print('probe',s,round(times(rows,s),3))
    for a,b in [('bounds','height'),('tagged','predicate'),('full','predicate')]:
        print(a,'to',b,round(-delta(rows,a,b),3),'ms saved;',round(saving(rows,a,b),2),'%; wins',sum(r[b]<r[a] for r in rows),'/10')
answers.update(boundsbranch=184875,fullbranch=1242)
rows=read('branches',('bounds','full','boundsbranch','fullbranch'),8,1,1e6)
for a in ('bounds','full'):
    b=a+'branch'
    print(a,'to nested if',round(times(rows,a),3),'->',round(times(rows,b),3),
          'ms;',round(saving(rows,a,b),2),'% saved; wins',sum(r[b]<r[a] for r in rows),'/8')
