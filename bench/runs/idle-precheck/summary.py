from collections import Counter,defaultdict
import csv
from random import Random
from statistics import mean,median

def measured(path):
    with open(path) as f:
        return [r for r in csv.DictReader(f,delimiter='\t') if int(r['block'])]
runs=measured('runs.tsv')
rows=measured('samples.tsv')
total=Counter()
byblock=defaultdict(Counter)
for r in rows:
    k=tuple(int(r[t]) for t in ('pre','post','contended'))
    total[k]+=int(r['count'])
    byblock[r['block']][k]+=int(r['count'])
def cell(c,pre,post):
    return c[pre,post,0]+c[pre,post,1]
n=sum(total.values())
later=cell(total,0,1)
both=cell(total,1,1)
preonly=cell(total,1,0)
print('Entries (excluding shutdown):',n)
for i in (0,1):
    for j in (0,1):
        print(i,j,cell(total,i,j),total[i,j,1])
print('post-ready shares pre-ready vs late:',100*both/(both+later),100*later/(both+later))
print('pre-ready % all entries:',100*(both+preonly)/n)
print('contended % late:',100*total[0,1,1]/later)
print('median counts per run:',[median(cell(c,*k) for c in byblock.values()) for k in [(0,0),(0,1),(1,0),(1,1)]])
for build in ('stock','observe','recheck'):
    a=[r for r in runs if r['build']==build]
    if a:
        print(build, 'medians ms/global/local/steals',*[median(int(r[k]) for r in a) for k in ('ms','global','local','steals')])
a={r['block']:int(r['ms']) for r in runs if r['build']=='stock'}
b={r['block']:int(r['ms']) for r in runs if r['build']=='recheck'}
d=[b[k]-a[k] for k in a.keys()&b.keys()]
if d:
    d.sort()
    rng=Random(2911)
    boot=sorted(mean(rng.choices(d,k=len(d))) for _ in range(20000))
    print('paired recheck-stock: n, wins, ties, mean ms, median ms, bootstrap 95% interval for mean ms:',len(d),sum(x<0 for x in d),d.count(0),mean(d),median(d),boot[500],boot[19499])
print('shutdown',sum(int(r['stopped']) for r in runs if r['build']=='observe'))
