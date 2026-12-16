"""Check paired ARM64 or AMD64 launches and report warm throughput. Python 3.9+."""
from pathlib import Path
from statistics import median
import argparse

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--amd64', action='store_true')
parser.add_argument('saved', type=Path, nargs='?', default=Path('saved'))
args = parser.parse_args()
root = args.saved
# The free loop budget can increase when an AVL site returns unused space.
loopbytes = (376 if args.amd64 else 95)*1024
name = 'series'
runs = {}
for line in (root/name).read_text().splitlines():
    t = line.split()
    if t[0]=='run':
        job, rnd, mode=t[1],int(t[2]),t[3]
        key=(job,rnd,mode)
        assert key not in runs
        runs[key]=d={'times':[], 'native':[]}
    elif t[0]=='counts':
        d['red']=int(t[2])
    elif t[0]=='gc':
        assert t[2]=='0'
        d['gc']=int(t[1])
    elif t[0]=='elapsed':
        d['times'].append(int(t[1])/1e6)
        d['native'].append(int(t[3]))
    elif t[0]=='stats:':
        if t[1]=='AVL': d['avl']=int(t[5])
        if t[1]=='loop': d['sites']=int(t[3])
        if t[2]=='admission':
            d['attempts'],d['limited'],d['free']=map(int,t[3::2][:3])
    else:
        d['answer']=line

assert len(runs)==275
for (job,rnd,mode),d in runs.items():
    ref=runs[job,0,'ref']
    for f in ('answer','red','gc'):
        assert d[f]==ref[f], (job,rnd,mode,f,d[f],ref[f])
    if mode=='ref': continue
    assert len(d['times'])==(0 if job=='lateavl' else 3 if job.startswith('after') else 2)
    if mode=='new':
        assert d['sites']<=d['attempts']<=512 and 0<=d['free']<=loopbytes+(1024 if args.amd64 and job=='lateavl' else 0)
    else:
        assert d['sites']<=16
    if job=='lateavl': assert d['avl']>0
    if job=='aftersix':
        assert (d['native'][1]>0)==(mode=='new')
    if job.startswith('load') and mode=='new':
        assert d['sites']>16 and d['native'][0]>0
print(name, '12 alternating pairs, ms, paired throughput and wins')
print('job         phase     old     new    ratio  wins   sites old/new   free')
for job,rnd,mode in runs:
    if mode!='ref': continue
    old,new=([runs[job,r,b] for r in range(1,13)] for b in ('old','new'))
    if job=='lateavl':
        print(job, 'new sites',new[0]['sites'],'native descents',new[0]['avl'])
        continue
    for i,phase in enumerate(['first','late','again','total'] if job.startswith('after') else ['scan','late','total']):
        a,b=([sum(d['times']) if phase=='total' else d['times'][i] for d in seq] for seq in (old,new))
        ratios=[x/y for x,y in zip(a,b)]
        print('%-11s %-5s %7.3f %7.3f %7.3fx %2d/12   %3d/%3d      %5d'%(
            job,phase,median(a),median(b),median(ratios),sum(x>1 for x in ratios),
            old[0]['sites'],new[0]['sites'],new[0]['free']))
print('Answers, reductions and GC counts matched the interpreter.')
