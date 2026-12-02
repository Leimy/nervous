import csv,os,random,re,subprocess,sys
guest=sys.argv[1]
assert re.fullmatch(r'/[a-zA-Z0-9._/-]+',guest)
rng=random.Random(2922)
bridge=os.getenv('VZRUN','/Users/dave/srcs/9vz/vzrun/vzrun')
with open('deliveries.tsv','w',buffering=1) as f:
 w=csv.writer(f,delimiter='\t',lineterminator='\n')
 w.writerow('block build burst worker sender handler_sched marker_ns send_ns append_ns runnable_ns dispatch_ns run_ns handler_ns owner dest ahead moves adds state oncpu asleep'.split())
 for block in range(21):
  builds=['stock','proto'];rng.shuffle(builds)
  for b in builds:
   cmd=f'cd {guest}/{b} && ./nervous -s -p 4 -X ../burst.nvb run 500 >../out >[2]../stats && cat ../out ../stats'
   s=subprocess.check_output([bridge,'-t','60',cmd],text=True)
   assert s.startswith("'ok\n") and '572312 sent, 0 dropped' in s and '89 completed, 0 faulted' in s
   events=[tuple(map(int,r)) for r in re.findall(r'^event (\d+) (-?\d+) (\d+) (\d+)$',s,re.M)]
   timers=sorted((a,e) for _,t,a,e in events if t==-1)
   sleeps=[(sc,a,e) for sc,t,a,e in events if t==-2]
   marks={t:(a,i) for i,t,a,_ in events if t>0}
   trace={r[0]:r[1:] for line in s.splitlines() if line.startswith('worker ') for r in [list(map(int,line.split()[1:]))]}
   assert len(trace)==104 and len(timers)==13 and len(marks)==221
   for j,(arm,due) in enumerate(timers):
    assert due-arm==40000000
    asleep=len({i for i,a,e in sleeps if a<=arm+10000000 and e>=due-10000000})
    for i in range(1,9):
     key=(13-j)*100+10+i
     start,src=marks[key];end,dst=marks[key+10]
     send,app,enq,dispatch,run,owner,dest,ahead,moves,adds,state,oncpu=trace[key]
     times=[start,send,app,enq,dispatch,run,end]
     assert times==sorted(times) and due<=start and adds>=1,(key,times,trace[key])
     w.writerow([block,b,j,i,src,dst,*times,owner,dest,ahead,moves,adds,state,oncpu,asleep])
