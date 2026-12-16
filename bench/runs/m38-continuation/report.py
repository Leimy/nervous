from pathlib import Path
from statistics import median,mean
from collections import defaultdict,Counter
import gzip,math,sys
root=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent/'limb'
def rows(file):
    p=root/file
    lines=p.read_text() if p.exists() else gzip.decompress((root/(file+'.gz')).read_bytes()).decode()
    for s in lines.splitlines(): yield s.split()
ref={(k,int(i)):int(r) for k,i,w,r in rows('ref')}
assert len(ref)==39
arm = any((root/name).exists() for name in ('gaps','gaps.gz'))
if not arm: ref={key:v for key,v in ref.items() if not key[0].startswith(('busy','peer'))}
assert len(ref)==(39 if arm else 24)
stats={}
counters={}
for file in ["times"]:
    for k,*x in rows(file):
        i,r,on,ticks,n,hz,whole,red,gc,disp,sites,work,pauses,resumes,ent,ret,cont,links,retries,again=map(int,x)
        assert ref[k,i]==red and 0<ticks<=whole and (23900000<hz<24100000 if arm else hz==1000000000 and links==0)
        assert pauses==again and pauses>=resumes and sites>0
        key=k,i,r,on,n
        assert key not in stats
        stats[key]=ticks*1e6/hz
        cnt=sites,red,work,pauses,resumes,links,disp
        assert counters.setdefault((k,i,on,n),cnt)==cnt
assert len(stats)==(9280 if arm else 5920)
seen=Counter()
for k,i,on,tag,*fields in rows('real'):
    assert tag=='stats:'
    key=k,int(i),int(on),0
    sites,red,work,pauses,resumes,links,disp=counters[key]
    if fields[0]=='dispatches':
        assert (int(fields[1][:-1]),int(fields[3]))==(disp,red)
    elif fields[1]=='direct':
        assert int(fields[2])==links
    elif fields[1]=='slices':
        assert (int(fields[2]),int(fields[4]))==(pauses,resumes)
    elif fields[0]=='loop':
        assert (int(fields[2]),int(fields[6]))==(sites,work)
    seen[key]+=1
assert len(seen)==2*len(ref) and set(seen.values())=={5}
hist=defaultdict(Counter)
totals={}
for file in (['gaps'] if arm else []):
    for k,i,r,on,kind,*x in rows(file):
        key=k,int(i),int(r),int(on)
        if kind=='gap':
            gc,t,count=map(int,x)
            hist[key][t]+=count
        else:
            n,ticks,longest,maxcharge,extra=map(int,x)
            assert n==sum(hist[key].values()) and maxcharge<=1001 and key not in totals
            totals[key]=n
assert len(totals)==(15*16*2 if arm else 0)
def pct(h,q):
    n=math.ceil(q*sum(h.values()))
    for t in sorted(h):
        n-=h[t]
        if n<=0:
            assert t<4096
            return t/24
def series(k,i,ns):
    return [[mean(stats[k,i,r,on,n] for n in ns) for r in range(1,17)] for on in [0,1]]
print('Warm worker us off/on, paired time saved %, wins/16, sites off/on, links off/on, pause/retry successes on')
heavy=[]
for k,i in ref:
    if k.startswith(('peer','busy')):continue
    a,b=series(k,i,range(20,24))
    if k=="heavy":heavy.append(median(100*(1-y/x) for x,y in zip(a,b)))
    u,v=[counters[k,i,o,23] for o in [0,1]]
    print(k,i,'%.3f %.3f %.2f'%(median(a),median(b),median(100*(1-y/x) for x,y in zip(a,b))),sum(y<x for x,y in zip(a,b)),u[0],v[0],u[5],v[5],v[3],v[4])
print('Heavy median time saved %',round(median(heavy),3))
if arm: print('Peer waits: p95 us off/on, p99 us off/on, rotations off/on')
for k,i in ref:
    if not k.startswith(('peer','busy')):continue
    a,b=[sum((hist[k,i,r,o] for r in range(1,17)),Counter()) for o in [0,1]]
    print(k,i,*[round(pct(h,q),3) for q in [.95,.99] for h in [a,b]],sum(a.values()),sum(b.values()))
if arm: print('All peer waits',sum(totals.values()))
print('through_fair cold and warm, 16 launches, 23 warm jobs per process')
for ns in [[0],range(1,24)]:
    a,b=series('through_fair',0,ns)
    print('process medians',median(a),median(b),'paired saving',median(x-y for x,y in zip(a,b)),'wins',sum(x>y for x,y in zip(a,b)))
    print('individual medians',*[median(stats['through_fair',0,r,on,n] for r in range(1,17) for n in ns) for on in [0,1]])


if arm:
    outer={}
    for k,*x in rows(sys.argv[2] if len(sys.argv)>2 else 'outer'):
        i,r,on,n,hz,t,red,gc,dispatch=map(int,x)
        assert ref[k,i]==red and t>0 and 23900000<hz<24100000
        key=k,i,r,on,n
        assert key not in outer
        outer[key]=t*1e6/hz
    print("Launcher timer with original scheduler and loop counters, us and paired time saved %")
    for phase,ns in [('first',[0]),('warm',range(20,24))]:
        d=[]
        for k,i in [('through_fair',0)]+[('heavy',i) for i in range(9)]:
            a,b=[[mean(outer[k,i,r,on,n] for n in ns) for r in range(1,25)] for on in [0,1]]
            diff=median(100*(1-y/x) for x,y in zip(a,b))
            if k=='heavy': d.append(diff)
            print(phase,k,i,round(median(a),3),round(median(b),3),round(diff,3))
        print(phase,"heavy median time saved %",round(median(d),3))
