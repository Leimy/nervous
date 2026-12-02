"""Read guest stats files from samples/ and (optionally) ks/; write normalized trial tables."""
from pathlib import Path
from statistics import median, mean
from math import ceil
from collections import Counter, defaultdict
import csv
rows=[]; bursts=[]; kr=[]; syncs=[]
ph='other actor shard gate idle_gate wake_gate sem gc'.split()
def write(path,rows):
 with open(path,'w') as f:
  w=csv.DictWriter(f,fieldnames=rows[0],delimiter='\t',lineterminator='\n');w.writeheader();w.writerows(rows)
def pct(a,p):return sorted(a)[ceil(len(a)*p)-1]
def loadfile(f):
 build,num=f.name.split('.'); b=int(num); data=f.read_text()
 assert '572312 sent, 0 dropped' in data and '89 completed, 0 faulted' in data
 def records(k):return [list(map(int,l.split()[1:])) for l in data.splitlines() if l.startswith(k+' ')]
 ev=records('event');marks={tag:(t,sc) for sc,tag,t,end in ev if tag>0}
 stage={r[0]:r[1:] for r in records('worker')};owner={r[0]:r[1:] for r in records('owner')}
 times=sorted((t,end) for _,tag,t,end in ev if tag==-1)
 assert len(times)==13 and len(marks)==221 and len(stage)==104
 if build in ('owner','kernel'):assert len(owner)==104
 transfers=defaultdict(list)
 for tag,at,new in records('transfer'):transfers[tag].append((at,new))
 if build=='kernel':
  sc,pid,u0,k0,v0,u1,k1,v1=records('kernel')[0]
  assert sc==b%4 and u0<=v0<u1<=v1 and k0<k1
  mid0=(v0+u0)//2; mid1=(v1+u1)//2
  def convert(k):return mid0+round((k-k0)*(mid1-mid0)/(k1-k0))
  sys=defaultdict(list)
  for j,typ,t in records('ke'):
   sys[j].append((convert(t),typ))
  spans={r[0]:r[1:] for r in records('wspan')}; assert len(spans)==104
  syncs.append(dict(block=b,sc=sc,start_width=v0-u0,end_width=v1-u1,offset_change=(mid1-k1)-(mid0-k0)))
 for j,(arm,due) in enumerate(times):
  base=(13-j)*100
  release=marks[base+18][0]; end=marks[base+90][0]
  assert due-arm==40000000 and due<=release<end
  quiet=len({i for i,t,start,stop in ev if t==-2 and start<=arm+10000000 and stop>=due-10000000})
  bursts.append(dict(build=build,block=b,burst=j,active_ns=end-release,asleep=quiet))
  for i in range(1,9):
   tag=base+10+i
   start,src=marks[tag];h,dst=marks[tag+10]
   send,append,enq,disp,run,own,dest,ahead,moves,adds,state,oncpu=stage[tag]
   stamps=[start,send,append,enq,disp,run,h]
   assert stamps==sorted(stamps) and adds>=1 and dst==dest and state==3 and oncpu==0
   parts=owner.get(tag,[-1]*12)
   if tag in owner:
    assert all(x>=0 for x in parts) and sum(parts[:8])==(0 if moves else disp-enq)
   r=dict(build=build,block=b,burst=j,worker=i,owner=own,dest=dest,ahead=ahead,moves=moves,
          total=h-start,wait=disp-enq,
          long_sleep=sum(max(0,min(disp,y)-max(enq,x)) for sc0,k,x,y in ev if k==-2 and sc0==own) if not moves else -1,
          **dict(zip(ph+['precredit','release','postcredit','unmatched'],parts)))
   if build=='route':
    assert len(transfers[tag])==moves
    legs=[(enq,own),*transfers[tag],(disp,dest)]
    assert legs[-2][1]==dest and all(a<=b0 for (a,_),(b0,_) in zip(legs,legs[1:]))
    r['long_sleep']=sum(max(0,min(z,y)-max(a,x)) for (a,id0),(z,_) in zip(legs,legs[1:]) for sc0,k,x,y in ev if k==-2 and sc0==id0)
    assert 0<=r['long_sleep']<=r['wait']
   rows.append(r)
   if build!='kernel' or moves or dest!=sc: continue
   ws,issue,released,we=spans[tag]
   if not we:continue
   left=max(released,enq,ws); right=min(we,disp)
   if left>=right:continue
   # Match a unique kernel wake and first run for this semaphore return.
   # Give calibrated clocks 10 us tolerance at the two syscall boundaries.
   # The run that returns to Nervous must follow ready and precede wait exit.
   chosen=[(q,t) for (q,te),(t,ty) in zip(sys[j],sys[j][1:]) if te==4 and ty==3
            and issue-10000<=q<=released+10000 and q<=t<=we+10000 and t>=ws]
   valid=len(chosen)==1
   q,t=chosen[0] if valid else (-1,-1)
   kr.append(dict(block=b,burst=j,worker=i,tail_ns=h-start,
                  ready_ns=q,run_ns=t,credit_begin=issue,credit_end=released,
                  wait_end=we,from_ns=left,to_ns=right,matched=int(valid),
                  ready_overlap=max(0,min(right,t)-max(left,q)) if valid else -1))
for directory in ['samples','ks','rs']:
 for f in sorted(Path(directory).glob('*.*')):loadfile(f)
write('workers.tsv',rows);write('bursts.tsv',bursts)
if kr:write('kernel.tsv',kr);write('sync.tsv',syncs)
rates={}
for build in ('stages','owner','kernel','repeat','route'):
 rr=[r for r in rows if r['build']==build and r['block'] and r['burst']]
 if not rr:continue
 bb=[r for r in bursts if r['build']==build and r['block'] and r['burst']]
 rates[build]={i:40000*12*1000/sum(r['active_ns'] for r in bb if r['block']==i) for i in set(r['block'] for r in bb)}
 ordered=sorted(rr,key=lambda r:r['total']);band=ordered[ceil(.94*len(rr))-1:ceil(.96*len(rr))]
 steady=[r for r in band if r['moves']==0];p95=ordered[ceil(.95*len(rr))-1]
 print(build,'active M/s',median(rates[build].values()),'p50/95/99 ms',[pct([r['total'] for r in rr],q)/1e6 for q in (.50,.95,.99)],'quiet',Counter(r['asleep'] for r in bb),'p95 row',p95)
 print('long sleep overlap from existing markers',len(steady),sum(r['long_sleep'] for r in steady)/sum(r['wait'] for r in steady))
 if build=='route':
  print('all leg overlap',len(band),sum(r['long_sleep'] for r in band)/sum(r['wait'] for r in band),'majority',sum(2*r['long_sleep']>r['wait'] for r in band),'moved',sum(r['moves']>0 for r in band))
  for subset in [steady,[r for r in band if r['moves']]]:
   if subset:print('leg group',len(subset),sum(r['long_sleep'] for r in subset)/sum(r['wait'] for r in subset))
 if build in ('owner','kernel'):
  print('band,stable,empty',len(band),len(steady),sum(r['ahead']==0 for r in steady),'mean total/wait',*[mean(r[k] for r in steady)/1e6 for k in ['total','wait']])
  print('band shares of wait',{k:round(100*sum(r[k] for r in steady)/sum(r['wait'] for r in steady),2) for k in ph+['precredit','release','postcredit','unmatched']})
  print('phase majority',Counter(max(ph,key=r.get) for r in steady))
if 'owner' in rates: print('paired probe throughput %', median(100*(v/rates['stages'][b]-1) for b,v in rates['owner'].items()))
if kr:
 slow=[r for r in kr if r['block'] and r['burst'] and r['to_ns']-r['from_ns']>=1_000_000]
 good=[r for r in slow if r['matched']]
 print('kernel >=1 ms spans: eligible,matched',len(slow),len(good),'ready share in matched',sum(r['ready_overlap'] for r in good)/sum(r['to_ns']-r['from_ns'] for r in good) if good else None)
 for k in ['start_width','end_width','offset_change']:print('sync',k,'max abs',max(abs(r[k]) for r in syncs))

if kr:
 # Several messages can wait for a single scheduler wake. Also count it once.
 unique={(r['block'],r['credit_begin'],r['wait_end']):r for r in good}
 widths=[(r['run_ns']-r['ready_ns'])/1e6 for r in unique.values()]
 print('distinct slow wakes',len(unique),'median / p95 ready->run ms',median(widths),pct(widths,.95))
 delays=[(r['wait_end']-r['run_ns'])/1000 for r in unique.values()]
 print('run->return us min/median/max',min(delays),median(delays),max(delays))
