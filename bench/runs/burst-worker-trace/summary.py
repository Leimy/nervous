import csv
from collections import Counter
from math import ceil
from statistics import mean,median

def read():
 with open('deliveries.tsv') as f:
  return [{k:(v if k=='build' else int(v)) for k,v in row.items()} for row in csv.DictReader(f,delimiter='\t') if int(row['block']) and int(row['burst'])]
def stages(r):
 t=[r[k] for k in ['marker_ns','append_ns','runnable_ns','dispatch_ns','handler_ns']]
 return [(b-a)/1000 for a,b in zip(t,t[1:])]
def total(r): return (r['handler_ns']-r['marker_ns'])/1000
def describe(rs):
 return [mean(x) for x in zip(*map(stages,rs))]
def pct(rs,p):
 return sorted(rs,key=total)[ceil(len(rs)*p)-1]
if __name__=='__main__':
 rows=read()
 for b in ['stock','proto']:
  rr=sorted((r for r in rows if r['build']==b),key=total)
  if not rr: continue
  n=len(rr);one=pct(rr,.95);band=rr[ceil(.94*n)-1:ceil(.96*n)];tail=rr[ceil(.95*n)-1:]
  print(b,n,'p50/95/99 us',*[round(total(pct(rr,p)),2) for p in (.5,.95,.99)])
  print('p95 row',one['block'],one['burst'],one['worker'],stages(one))
  for name,sub in [('p94–96',band),('top 5%',tail)]:
   components=describe(sub)
   print(name,len(sub),'us',[round(x,2) for x in components],'sum',round(sum(components),2),'percent',[round(100*x/sum(components),1) for x in components])
   print('ahead',Counter(r['ahead'] for r in sub),'stolen',sum(r['moves']>0 for r in sub),'remote delivery',sum(r['sender']!=r['owner'] for r in sub))
  print('states',Counter(r['state'] for r in rr),'oncpu',sum(r['oncpu'] for r in rr),'not 4 asleep',sum(r['asleep']!=4 for r in rr))
 a=[r for r in rows if r['build']=='stock'];b=[r for r in rows if r['build']=='proto']
 both=sorted(set(r['block'] for r in a)&set(r['block'] for r in b))
 if both: print('pairs proto worse at p95',sum(total(pct([r for r in b if r['block']==i],.95))>total(pct([r for r in a if r['block']==i],.95)) for i in both),'/',len(both))
