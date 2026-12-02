from pathlib import Path
from statistics import median
import re,sys
def read(name,n):
 rows={}
 for l in Path(name).read_text().splitlines():
  b,a,*rest=l.split(); k=(int(b),a if name=='timings' else (a,rest[0])); assert k not in rows
  rows[k]=round(float(re.search(r'wall ([0-9.]+)s',l)[1])*1000)
 assert len(rows)==(n+1)*(5 if name=='timings' else 4)
 return {a:[rows[i,a] for i in range(1,n+1)] for i,a in rows if i==0}
def diff(x,y):
 ds=[a-b for a,b in zip(x,y)]
 return median(ds),sum(d>0 for d in ds)
rows=read('timings',20)
for a,x in rows.items():print(a,median(x),'ms; paired saving vs baseline',diff(rows['old'],x))
print('new minus control',diff(rows['new'],rows['control']))
for a,x in read('trials',12).items(): print(a,median(x),'ms')
for p in ['otp.log','otp-pool.log']:
 data=[int(l.split()[1])/1000 for l in Path(p).read_text().splitlines() if re.match(r'^[1-9]',l)]
 assert len(data)==12
 print(p,median(data),'ms')
