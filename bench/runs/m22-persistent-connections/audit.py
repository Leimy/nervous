from collections import Counter, defaultdict
from pathlib import Path
from statistics import median
import re

prime=bytearray(b'\1')*250001
prime[:2]=bytes(2)
for d in range(2,501):
 if prime[d]: prime[d*d::d]=bytes(len(prime[d*d::d]))
prefix=[0]
for x in prime: prefix.append(prefix[-1]+x)
assert prefix[-1]==22044

data=defaultdict(dict)
expected={v:Counter() for v in (21,22)}
for line in Path('host.txt').read_text().splitlines()[1:]:
 r,k,m,v,t=line.split()
 r,k,v=int(r),int(k),int(v)
 assert v not in data[r,k,m]
 data[r,k,m][v]=float(t)
 expected[v].update((lo,min(250000,lo+k-1)) for lo in range(2,250001,k))
assert len(data)==30 and all(set(d)=={21,22} for d in data.values())
for _ in range(2):
 expected[22].update((lo,min(100,lo+19)) for lo in range(2,101,20))
for v in (21,22):
 actual=Counter()
 for host,accepts in (('arm',31),('peer',17)):
  lines=Path(f'{host}.{v}.log').read_text().splitlines()
  if v==22: assert lines.count("'connection")==accepts,(host,lines.count("'connection"))
  for line in lines:
   match=re.fullmatch(r"\$\{'computed, (\d+), (\d+), (\d+)\}",line)
   if not match: continue
   lo,hi,n=map(int,match.groups())
   assert prefix[hi+1]-prefix[lo]==n
   actual[lo,hi]+=1
 assert actual==expected[v]
print('Verified every range and prime count across 60 timed runs and two M22 smoke tests.')
print('M22 accepted exactly one connection on each active worker in every run.')

lines=['| Candidates per chunk | Workers | M21 | M22 | Speedup | M22 wins |','|---:|---:|---:|---:|---:|---:|']
for k in (25,1000,62500):
 for m in ('one','two'):
  pairs=[data[r,k,m] for r in range(1,6)]
  a,b=(median(row[v] for row in pairs) for v in (21,22))
  wins=sum(row[22]<row[21] for row in pairs)
  lines.append(f'| {k:,} | {m} | {a:.3f} s | {b:.3f} s | {a/b:.2f}× | {wins}/5 |')
Path('table.md').write_text('\n'.join(lines)+'\n')
