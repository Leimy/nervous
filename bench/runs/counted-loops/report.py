import re,sys
from statistics import median
from pathlib import Path
samples={}
for line in Path(sys.argv[1]).read_text().splitlines():
 b,w,off=line.split()[:3]
 ms=float(re.search(r'wall ([0-9.]+)s',line)[1])*1000
 if w in ('long','short'):
  ms=int(re.search(r'1 sent, 0 dropped to dead pids, (\d+) ns',line)[1])/1e6
 counts=re.search(r'dispatches (\d+), reductions (\d+)',line).groups()
 samples[int(b),w,int(off)]=ms,counts
assert len(samples)==170
for w in ('short','long','sum','near','ring'):
 pairs=[]
 for b in range(1,17):
  (off,x),(on,y)=samples[b,w,1],samples[b,w,0]
  assert x==y
  pairs.append((off,on))
 a,c=map(median,zip(*pairs))
 print(w,round(a,3),round(c,3),round(a/c,2),sum(on<off for off,on in pairs),'wins; median paired difference',round(median(on-off for off,on in pairs),3))
