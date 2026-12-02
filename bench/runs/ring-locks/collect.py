from pathlib import Path
import csv, os, re, random, subprocess, sys
w=sys.argv[1]
dest=Path('raw')
dest.mkdir(exist_ok=True)
fields='round sched placement probe forced ms remote sends_cross steals local_acq global_acq local_miss global_miss local_ns global_ns'.split()
with open('trials.tsv','w',buffering=1) as f:
 writer=csv.writer(f, delimiter='\t', lineterminator='\n'); writer.writerow(fields)
 for i in range(10):
  # Ten blocks in reproducible shuffled order. Block zero is warm-up.
  cases=[(n,p,k,0) for n in (2,4) for p in (0,1,2) for k in (0,1)]
  cases.extend([(1,0,0,0),(1,0,0,1),(1,0,1,1)])
  if i<=3: cases.extend((n,p,2,0) for n in (2,4) for p in (0,1))
  random.Random(321+i).shuffle(cases)
  for n,p,k,force in cases:
   cmd=f'cd {w}/src && ringplacement={p} ringprobe={k} ringforce={force} ./nervous -s -p {n} -X ../rings.nvb run >../out >[2]../stats && cat ../out ../stats'
   s=subprocess.check_output([os.environ.get('VZRUN','/Users/dave/srcs/9vz/vzrun/vzrun'),'-t','90',cmd],text=True,timeout=100)
   assert s.startswith('400000\n') and '440096 sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s
   rc=[list(map(int,x)) for x in re.findall(r'ringcounts \d+ (\d+) (\d+) (\d+)',s)]
   locks=[list(map(int,x)) for x in re.findall(r'locks \d+: (\d+) local, (\d+) global acquisitions; (\d+) local, (\d+) global ns waited',s)]
   assert len(rc)==len(locks)==n
   lm,gm,xs=map(sum,zip(*rc));la,ga,lt,gt=map(sum,zip(*locks))
   remote=sum(map(int,re.findall(r'own, (\d+) remote',s)))
   steals=sum(map(int,re.findall(r'steals (\d+) taken',s)))
   if p: assert steals==0
   if p==1 and k: assert xs==8-8//n,(n,xs)
   if p==2 and k: assert xs>=400000,(n,xs)
   ms=round(1000*float(re.search(r'wall ([\d.]+)s',s)[1]))
   writer.writerow([i,n,p,k,force,ms,remote,xs,steals,la,ga,lm,gm,lt,gt])
   if i in (3,9): (dest/f'{i}-{n}-{p}-{k}-{force}.log').write_text(s)
