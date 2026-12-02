import csv,subprocess,random
rng=random.Random(2908)
with open('erlang.tsv','w',buffering=1) as f:
 w=csv.writer(f,delimiter='\t',lineterminator='\n')
 w.writerow('block laps round worker arm_ns release_ns send_ns begin_ns end_ns'.split())
 for block in range(21):
  sizes=[20,500];rng.shuffle(sizes)
  for n in sizes:
   s=subprocess.check_output(['erl','+S','4:4','-noshell','-eval',f'ok=bursts:trial({n}),halt().'],text=True)
   rows=[list(map(int,line.split())) for line in s.splitlines()]
   assert len(rows)==104 and len({(r[0],r[1]) for r in rows})==104
   for r in rows:w.writerow([block,n,*r])
