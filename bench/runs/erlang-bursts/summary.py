import csv,math,sys
from statistics import median
with open('erlang.tsv') as f:
 rows=[{k:int(v) for k,v in r.items()} for r in csv.DictReader(f,delimiter='\t') if int(r['block']) and int(r['round'])!=13]
for n in (20,500):
 r=[x for x in rows if x['laps']==n]
 if not r:continue
 rates=[];cycle=[];first=[];w=[]
 for i in sorted(set(x['block'] for x in r)):
  active=elapsed=0
  for j in range(1,13):
   burst=[x for x in r if x['block']==i and x['round']==j]
   assert len(burst)==8
   x=burst[0];active+=x['end_ns']-x['release_ns'];elapsed+=x['end_ns']-x['arm_ns']
   first.append((min(x['begin_ns'] for x in burst)-x['release_ns'])/1000)
   w.extend((x['begin_ns']-x['send_ns'])/1000 for x in burst)
  rates.append(12*80*n*1000/active);cycle.append(12*80*n*1000/elapsed)
 print(80*n,'blocks',len(rates),'Mhop/s active,cycle',median(rates),median(cycle),'first us',median(first),'worker us p50/95/99',*[sorted(w)[math.ceil(len(w)*p)-1] for p in (.5,.95,.99)])
