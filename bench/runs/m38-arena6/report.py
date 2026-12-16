from pathlib import Path
from statistics import median, mean
import gzip
import sys

root = Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent/'results'
def read(name):
    p=root/name
    if p.exists():
        return p.read_text().splitlines()
    return gzip.decompress((root/(name+'.gz')).read_bytes()).decode().splitlines()

arm = (root/'arch').exists() and read('arch') == ['arm64']
jobs=['both','reverse','through_fair','loops_first','avl_first']
red={line.split()[0]:int(line.split()[1]) for line in read('ref')}
assert red['both']==red['reverse']==35541863
assert red['through_fair']==78064
assert red['loops_first']==red['avl_first']==1552434
timing={}
stats={}
for row in read('times'):
    k,*nums=row.split()
    i,v,j,t,whole,r,gc,disp,sites,work,*freq=map(int,nums)
    hz, = freq or [1000000000]
    assert (23900000<hz<24100000 if arm else hz==1000000000)
    assert 0<t<=whole and red[k]==r and work>0 and work<=r
    assert (k,i,v,j) not in timing
    timing[k,i,v,j]=t*1000000/hz
    state=sites,work,gc,disp
    assert stats.setdefault((k,v,j),state)==state
assert len(timing)==len(jobs)*16*2*24
for name in ['base','arena']:
    lines=read(name)
    assert lines.count('${327, 1242}')==2
    assert sum(line.startswith('attach failed ') for line in lines)==(6 if name=='base' and not arm else 0)
    assert sum(line.startswith('site ') and line.endswith(' ok') for line in lines)==(10 if name=='base' and not arm else 16)
assert len(read('real'))==50
for row in read('real'):
    k,v,tag,*f=row.split()
    sites,work,gc,disp=stats[k,int(v),0]
    assert tag=='stats:'
    if f[0]=='loop': assert (sites,work)==(int(f[2]),int(f[6]))
    if f[0]=='GC': assert int(f[1])==gc and int(f[3])==0
    if f[0]=='dispatches': assert (int(f[1][:-1]),int(f[3]))==(disp,red[k])
    if f[0]=='AVL' and k in ('loops_first','avl_first'):
        expected=arm or int(v)==1 or k=='avl_first'
        assert (int(f[2])>0)==expected and (int(f[4])>0)==expected
    if f[1]=='direct' and not arm: assert int(f[2])==0
    if f[1]=='direct' and arm and k=='through_fair': assert int(f[2])>0
for k in ['both','reverse']:
    assert stats[k,0,23][0]==(8 if arm else 5) and stats[k,1,23][0]==8
for v in [0,1]:
    assert stats['through_fair',v,23][0]==(3 if arm else 2)
assert stats['through_fair',0,23]==stats['through_fair',1,23]
if arm:
    for k in jobs:
        for j in range(24): assert stats[k,0,j]==stats[k,1,j]
print('Worker us baseline/integrated, median paired speedup, wins of 16, sites/work/collections before and after')
for phase,ns in [('cold',[0]),('warm',range(20,24))]:
    for k in jobs:
        a,b=[[mean(timing[k,i,v,n] for n in ns) for i in range(1,17)] for v in (0,1)]
        print(phase,k,'%.2f %.2f %.4fx'%(median(a),median(b),median(x/y for x,y in zip(a,b))),
              sum(x>y for x,y in zip(a,b)),*stats[k,0,ns[-1]][:3],*stats[k,1,ns[-1]][:3])
