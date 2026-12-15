from collections import Counter, defaultdict
from statistics import median, mean
from math import ceil
from pathlib import Path
import sys, gzip
data=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).parent/'saved'
def rows(name):
    p=data/name
    s=p.read_text() if p.exists() else gzip.decompress((data/(name+'.gz')).read_bytes()).decode()
    return [line.split() for line in s.splitlines()]

def pct(h,p):
    rank=ceil(sum(h.values())*p/100)
    for tick,n in sorted(h.items()):
        rank-=n
        if rank<=0:
            assert tick<4096
            return tick/24
    raise ValueError('empty')

policies=['stock','resume','score']
layouts=['old','arena']
for name in ['answers','solo']:
    assert len(rows(name))==9
    for order,ans,red in rows(name):
        i=int(order)
        xs=[]
        key=0
        for _ in range(256):
            xs.append(key+1)
            key=(key*(5+4*i)+2*i+1)%256
        xs.reverse()
        assert int(ans)==4*sum(k*sum(x*x for x in xs[:xs.index(k)]) for k in range(1,257))
        assert int(red)==(1495762 if name=='solo' else 4995791)
def analyze(name,rounds,skip):
    times=defaultdict(list)
    hist=defaultdict(Counter)
    totals={}
    checks={}
    for i,w,l,r,m,kind,*raw in rows(name):
        i,r=int(i),int(r)
        v=list(map(int,raw))
        key=i,w,l,r
        if kind=='row':
            n,hz,empty,red,gc,ticks,sites,native,pauses,resumes,hits=v
            assert red==(1495762 if m=='timed' else 4995791)
            assert 23900000<hz<24100000 and gc>0
            assert checks.setdefault((i,w,l,m,n),v[3:5]+v[6:])==v[3:5]+v[6:]
            if n and m=='timed':
                times[key].append((ticks-empty/10000)*1e6/hz)
        elif kind=='gap':
            gc,tick,count=v
            assert m=='wait'
            hist[key][tick]+=count
        else:
            n,ticks,top,maxcharge,extra=v
            assert kind=='total' and key not in totals and n==sum(hist[key].values()) and maxcharge<=1001
            totals[key]=n
    assert len(times)==len(hist)==len(totals)==9*6*rounds
    assert all(len(t)==4 for t in times.values())
    assert len(checks)==9*6*2*5
    print(name,'peer rotations',sum(totals.values()))
    print('policy order | solo us old arena | paired throughput gain % | peer p95 and p99 us old arena')
    for w in policies:
        series=[]
        for i in range(9):
            a,b=[[mean(times[i,w,l,r]) for r in range(1,rounds+1)] for l in layouts]
            hs=[sum((hist[i,w,l,r] for r in range(1,rounds+1)),Counter()) for l in layouts]
            result=[median(a),median(b),median(100*(x/y-1) for x,y in zip(a,b))]
            result.extend(pct(h,p) for p in [95,99] for h in hs)
            series.append(result)
            print(w,i,*(f'{x:.3f}' for x in result))
        print(w,'median 1-8',*(f'{median(col):.3f}' for col in zip(*series[1:])))
        for m in ['timed','wait']:
            for l in layouts:
                stages=[sorted({checks[i,w,l,m,t][2] for i in range(9)}) for t in [0]+list(range(skip,skip+4))]
                print(w,m,l,'site counts',*stages)
    return checks
early=analyze('time',18,12)

late=analyze('late',12,20)

# Separate peer replay, with site and reduction counters outside timed runs.
audit=defaultdict(list)
for i,w,n,kind,*fields in rows("sites"):
    audit[int(i),w,kind].append((int(n),fields))
assert len(audit)==9*3*4
for w in policies:
    segment=rows('map.'+w)
    assert len(segment)==5 and segment[-1][0]=='Bss'
    assert int(segment[-1][2],16)-int(segment[-1][1],16)==98304
    sizes=set()
    for i in range(9):
        sites=audit[i,w,'site']
        assert [n for n,f in sites]==[0]*6+[7,15,15]
        assert [int(f[3]) for n,f in sites]==list(range(9))
        assert all(f[5]=='1' for n,f in sites)
        assert {tuple(f[1:3]) for n,f in sites}=={
            ('spin','loop'),('probe','loop'),('search','loop'),('probe','call'),
            ('check','loop'),('search','post'),('batches','post'),('search','call'),('check','call')}
        size=sum(4*int(f[4]) for n,f in sites)
        top=sum((4*int(f[4])+63)//64*64 for n,f in sites)
        sizes.add((size,top))
        assert audit[i,w,'release']==[(24,[str(r),str(top)]) for r in range(9,0,-1)]
        counts=audit[i,w,'counts']
        native=audit[i,w,'native']
        assert [n for n,f in counts]==[n for n,f in native]==list(range(24))
        assert int(native[0][1][0])>0
        for n in range(20,24):
            row=late[i,w,'arena','wait',n]
            assert list(map(int,counts[n][1]))==[row[2],row[3],row[6]]
            assert row[2]==9 and row[6]==0 and late[i,w,'arena','timed',n][2]==8
            assert all(int(x)>0 for x in native[n][1][1:])
    assert len(sizes)==1
    print(w,'9 peer sites, code bytes and aligned bytes',*sizes.pop())
for prefix in ['','cont.','scored.']:
    assert '4480 nested grants with moving GC' in (data/(prefix+'jit.log')).read_text()
assert '24 simultaneous maximum-size blocks' in (data/'capacity').read_text()
print('Verified capacity, site publication, native work and releases.')
