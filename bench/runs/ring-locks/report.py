import csv,statistics as st
from pathlib import Path
rows=[{k:int(v) for k,v in x.items()} for x in csv.DictReader(open('trials.tsv'),delimiter='\t') if x['round']!='0']
def sel(n,p,k,f=0):return sorted([r for r in rows if (r['sched'],r['placement'],r['probe'],r['forced'])==(n,p,k,f)],key=lambda r:r['round'])
def m(rows,key):return st.median(r[key] for r in rows)
one=sel(1,0,0)
for n in (2,4):
 a,b,c=[sel(n,p,0) for p in range(3)]
 diff=[x['ms']-y['ms'] for x,y in zip(a,b)]
 print('sched',n,'medians, paired delta with range, fraction of slowdown removed',*[m(z,'ms') for z in (one,a,b,c)],st.median(diff),min(diff),max(diff),(m(a,'ms')-m(b,'ms'))/(m(a,'ms')-m(one,'ms')))
for p in [0,1]:
 for n in [2,4]:
  a=sel(n,p,1); b=sel(n,p,2)
  print('profile',p,n,'elapsed ms',m(a,'ms'),'cross',m(a,'sends_cross'),'sum global/local ms',m(a,'global_ns')/1e6,m(a,'local_ns')/1e6,'fraction scheduler-time',st.median((r['global_ns']+r['local_ns'])/(r['ms']*n*1e6) for r in a),'gross total ms',m(b,'ms'),m(b,'global_ns')/1e6,m(b,'local_ns')/1e6)
