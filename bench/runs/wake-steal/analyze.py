"""Run beside the guest samples/ directory. Wall intervals are in guest-clock ns."""
from pathlib import Path
import csv, re, sys
from statistics import median
from math import ceil
from random import Random
from collections import defaultdict
root=Path(sys.argv[1] if len(sys.argv)>1 else '.')
bursts=[]; workers=[]; runs=[]
def pct(xs,p): return sorted(xs)[ceil(p*len(xs))-1]
def table(name,rows):
 with (root/(name+'.tsv')).open('w') as f:
  w=csv.DictWriter(f,rows[0].keys(),delimiter='\t',lineterminator='\n');w.writeheader();w.writerows(rows)
for path in sorted((root/'samples').iterdir()):
 b,n,v=path.name.split('.'); b,n=int(b),int(n);s=path.read_text()
 assert '89 completed, 0 faulted' in s and f'{104+13*(16+88*n)} sent, 0 dropped' in s,path
 def records(k):return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith(k+' ')]
 ev=records('event');mark={tag:at for sc,tag,at,_ in ev if tag>0}
 timers=sorted((at,due) for sc,tag,at,due in ev if tag==-1)
 dest={a[0]:a[1:] for a in records('worker')}
 transfers=defaultdict(list)
 for tag,at,to in records('transfer'):transfers[tag].append((at,to))
 cnt=records('single')
 assert len(timers)==13 and len(mark)==221
 if not dest:
  assert not cnt and records('policy')==[[int(v=='sender')]]
 else:assert len(dest)==104 and len(cnt)==4
 steals=sum(x[1] for x in cnt); starts=sum(x[2] for x in cnt)
 if v=='base':assert steals==0
 sleeps=[(sc,a,z) for sc,tag,a,z in ev if tag==-2]; delays=[]; active=0
 for j,(a,z) in enumerate(timers):
  k=100*(13-j); q=len({sc for sc,t,e in sleeps if t<=a+10000000 and e>=z-10000000})
  dur=mark[k+90]-mark[k+18];assert z-a==40000000 and dur>0 and z<=mark[k+18]
  bursts.append(dict(block=b,laps=n,variant=v,burst=j,active_ns=dur,quiet=q))
  if j:active+=dur
  for i in range(1,9):
   tag=k+10+i
   if not dest:
    dt=mark[tag+10]-mark[tag]
    assert 0<=dt and mark[k+18]<=mark[tag]<=mark[tag+10]<=mark[k+90]
    workers.append(dict(block=b,laps=n,variant=v,burst=j,worker=i,latency_ns=dt,wait_ns=-1,sleep_ns=-1,moves=-1,ahead=-1,owner=-1,dest=-1))
    if j:delays.append(dt)
    continue
   send,app,enq,dis,run,own,final,ahead,moves,adds,state,oncpu=dest[tag]
   ts=[mark[tag],send,app,enq,dis,run,mark[tag+10]];assert ts==sorted(ts) and moves==len(transfers[tag]) and adds>=1
   legs=[(enq,own),*transfers[tag],(dis,final)];assert legs[-2][1]==final and all(t<=e for (t,_),(e,_) in zip(legs,legs[1:]))
   sleepy=sum(max(0,min(e,y)-max(t,x)) for (t,sc),(e,_) in zip(legs,legs[1:]) for id,x,y in sleeps if sc==id)
   assert 0<=sleepy<=dis-enq
   dt=ts[-1]-ts[0]
   workers.append(dict(block=b,laps=n,variant=v,burst=j,worker=i,latency_ns=dt,wait_ns=dis-enq,sleep_ns=sleepy,moves=moves,ahead=ahead,owner=own,dest=final))
   if j:delays.append(dt)
 remote=sum(map(int,re.findall(r'(\d+) remote, steals',s)))
 allsteals=sum(map(int,re.findall(r'steals (\d+) taken',s)))
 runs.append(dict(remote=remote,allsteals=allsteals,block=b,laps=n,variant=v,rate=12*80*n*1000/active,p95_ns=pct(delays,.95),single=steals,tagged=starts))
variants={r['variant'] for r in runs}
assert variants in ({'base','sender'}, {'base','help'})
assert {(r['block'],r['laps'],r['variant']) for r in runs} == {
 (block,laps,variant) for block in range(25) for laps in (20,500) for variant in variants}
for name,data in [('runs',runs),('workers',workers),('bursts',bursts)]:table(name,data)
rng=Random(912)
for n in sorted({r['laps'] for r in runs}):
 parts={}
 for v in sorted({r['variant'] for r in runs}):
  select=lambda r:r['variant']==v and r['block'] and r['laps']==n
  rr=parts[v]={r['block']:r for r in runs if select(r)};ww=sorted([r for r in workers if select(r) and r['burst']],key=lambda r:r['latency_ns'])
  if not rr:continue
  bb=[r for r in bursts if select(r) and r['burst']]; assert len(ww)==96*len(rr)
  band=ww[ceil(.94*len(ww))-1:ceil(.96*len(ww))]
  print(n,v,'blocks',len(rr),'median M/s',round(median(r['rate'] for r in rr.values()),4),'p50/p95/p99 ms',[round(pct([r['latency_ns'] for r in ww],p)/1e6,4) for p in (.5,.95,.99)],'quiet',sum(r['quiet']==4 for r in bb),'/',len(bb),'single/tagged',sum(r['single'] for r in rr.values()),sum(r['tagged'] for r in rr.values()),'band sleep share',round(sum(r['sleep_ns'] for r in band)/sum(r['wait_ns'] for r in band),3) if band[0]['wait_ns']>=0 else 'untraced')
 print('median remote enqueues / total steals, including warm-up burst',
       {v:(median(r['remote'] for r in data.values()),median(r['allsteals'] for r in data.values())) for v,data in parts.items() if data})
 for v in parts.keys()-{'base'}:
  ids=sorted(parts['base'].keys() & parts[v].keys())
  for key in ['rate','p95_ns']:
   ds=[100*(parts[v][i][key]/parts['base'][i][key]-1) for i in ids]
   cis=sorted(median(rng.choices(ds,k=len(ds))) for _ in range(10000))
   print(n,v,key,'median paired %',round(median(ds),2),'bootstrap 95%',round(cis[250],2),round(cis[9749],2),'improved',sum(d>0 if key=='rate' else d<0 for d in ds),'/',len(ds))
