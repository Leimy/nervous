"""Run from output directory, passing the absolute guest experiment path."""
import csv
import os
import random
import re
import subprocess
import sys

guest=sys.argv[1]
assert re.fullmatch(r'/[A-Za-z0-9._/-]+',guest)
bridge=os.getenv('VZRUN','/Users/dave/srcs/9vz/vzrun/vzrun')
rng=random.Random(2908)
with open('bursts.tsv','w',buffering=1) as bf, open('workers.tsv','w',buffering=1) as wf:
    bursts=csv.writer(bf,delimiter='\t',lineterminator='\n')
    workers=csv.writer(wf,delimiter='\t',lineterminator='\n')
    bursts.writerow('block build laps burst arm_ns due_ns release_ns first_ns end_ns n_asleep'.split())
    workers.writerow('block build laps burst worker sender_sched receiver_sched send_ns begin_ns'.split())
    for block in range(21):
        sizes=[20,500]
        rng.shuffle(sizes)
        for laps in sizes:
            builds=['stock','proto']
            rng.shuffle(builds)
            for b in builds:
                cmd=(f'cd {guest}/{b} && ./nervous -s -p 4 -X ../burst.nvb run {laps} '
                     '>../out >[2]../stats && cat ../out ../stats')
                s=subprocess.check_output([bridge,'-t','60',cmd],text=True)
                sent=104+13*(16+88*laps)
                assert s.startswith("'ok\n") and f'{sent} sent, 0 dropped' in s and '89 completed, 0 faulted' in s,s[-3000:]
                rows=[tuple(map(int,r)) for r in re.findall(r'^event (\d+) (-?\d+) (\d+) (\d+)$',s,re.M)]
                timers=sorted((t,end) for _,tag,t,end in rows if tag==-1)
                sleeps=[(i,t,end) for i,tag,t,end in rows if tag==-2]
                marks={tag:(t,i) for i,tag,t,_ in rows if tag>0}
                assert len(timers)==13 and len(marks)==13*17
                for j,(arm,due) in enumerate(timers):
                    base=(13-j)*100
                    release=marks[base+18][0]
                    end=marks[base+90][0]
                    assert due-arm==40000000 and due<=release<end
                    starts=[]
                    for i in range(1,9):
                        send,src=marks[base+10+i]
                        begin,dst=marks[base+20+i]
                        assert release<=send<=begin<=end
                        workers.writerow([block,b,laps,j,i,src,dst,send,begin])
                        starts.append(begin)
                    asleep=len({i for i,t,e in sleeps if t<=arm+10000000 and e>=due-10000000})
                    bursts.writerow([block,b,laps,j,arm,due,release,min(starts),end,asleep])
