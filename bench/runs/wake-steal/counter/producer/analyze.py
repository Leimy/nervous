"""Attribute intervals between consecutive offered requests in the instrumented 450/s run."""
import argparse
from bisect import bisect_right
from collections import Counter
import csv
from pathlib import Path
import runpy
from statistics import median
import struct

PHASES = ('timer_planned','timer_overdue','helper_start','read_call','reply_delivery',
          'actor_ready','dispatched','other_wait')
KSTATES = {3:'running',4:'ready',5:'sleep'}

def records(folder, name, fmt):
    return list(struct.iter_unpack('<'+fmt,(folder/(name+'.bin')).read_bytes()))

def kernel_transitions(events, pid, cal):
    # Interpolate between two bracketed SUser events without using wall time.
    a,b = cal
    left = (a[0]+a[2])//2
    right = (b[0]+b[2])//2
    assert a[0]<=a[2]<b[0]<=b[2] and b[1]>a[1]
    es = [(t,k) for proc,k,t in events if proc==pid and k in KSTATES]
    if es != sorted(es,key=lambda x:x[0]):
        # A stale/out-of-order guest ring record makes this PID's kernel
        # residency uncertain. Keep all independent userspace measurements.
        return []
    changes = []
    for i,(t,k) in enumerate(es):
        # Only label ready time when bounded by an actual run event.
        state = KSTATES[k]
        if k==4 and (i+1==len(es) or es[i+1][1]!=3): state='unconfirmed'
        changes.append((left+(t-a[1])*(right-left)//(b[1]-a[1]),state))
    return changes

def timeline(folder, rows):
    scheduler,helper,slot = records(folder,'pids','qqq')[0]
    cal = records(folder,'cal','qqq')
    events = records(folder,'kernel','IIq')
    assert [t for p,k,t in events if p==scheduler and k==13] == [q[1] for q in cal]
    assert {k for p,k,t in events} <= {3,4,5,7,13}, 'unknown scheduling event'
    changes = []
    def add(t, field, value): changes.append((t,field,value))
    kernel = {field:kernel_transitions(events,pid,cal)
              for field,pid in [('scheduler',scheduler),('helper',helper)]}
    if all(kernel.values()):
        for field, seq in kernel.items():
            for t,state in seq: add(t,field,state)
    actors = records(folder,'actor','qqq')
    assert actors == sorted(actors,key=lambda a:a[0])
    offers = {val:t for t,k,val in actors if k==6}
    assert list(offers)==list(range(480)) and sum(k==6 for _,k,_ in actors)==480
    waits=[(t,k,arg) for t,k,arg in actors if k in (7,8)]
    assert len(waits)%2==0
    for (t,k,ms),(z,ret,rc) in zip(waits[::2],waits[1::2]):
        assert k==7 and ret==8 and z>=t and ms>=0
        add(t,'idle',(t,z,ms,rc))
        add(z,'idle',None)
    states = [(t,k,arg) for t,k,arg in actors if k in (1,2,3,4)]
    labels = {1:'dispatched',2:'actor_ready',3:'other_wait',4:'timer_planned'}
    for i,(t,k,arg) in enumerate(states):
        add(t,'actor',labels[k])
        if k==4:
            wake,kind,_ = states[i+1]
            assert kind==2
            if arg<wake: add(max(t,arg),'actor','timer_overdue')
    reads = records(folder,'clock','qqqqq')
    samples = {}
    for i,(req,begin,end,delivery,wall) in enumerate(reads):
        assert req<=begin<=end<=delivery and (i==0 or reads[i-1][3]<=req)
        for t,v in [(req,'helper_start'),(begin,'read_call'),(end,'reply_delivery'),(delivery,None)]:
            add(t,'read',v)
        # The sampled wall time lies inside this syscall. Nearby reads estimate
        # the slowly changing clock offset; clamp to this read's hard brackets.
        offsets=[(r[1]+r[2])//2-r[4] for r in reads[max(0,i-5):i+6]]
        point=min(end,max(begin,wall+int(median(offsets))))
        assert wall not in samples
        samples[wall]=(point,begin,end)
    mapped = [samples[rows[i]['issued']] for i in range(480)]
    assert all(mapped[i][0]<=offers[i] for i in range(480))
    assert all(offers[i]<mapped[i+1][0] for i in range(479))
    changes.sort(key=lambda v:v[0])
    # The outer read request covers helper wake, the syscall itself and
    # scheduler publication. Its delivery precedes the normal runnable enqueue.
    state=dict(scheduler='unknown',helper='unknown',actor='unknown',read=None,idle=None)
    times=[]; parts=[]
    for t,field,v in changes:
        state[field]=v
        segment=(state['read'] or state['actor'],state['scheduler'],state['helper'],state['idle'])
        if times and times[-1]==t: parts[-1]=segment
        else: times.append(t);parts.append(segment)
    result=[]
    for i in range(1,480):
        start,stop=mapped[i-1][0],mapped[i][0]
        pos=bisect_right(times,start)-1
        assert pos>=0
        sums=Counter()
        t=start
        while t<stop:
            z=min(stop,times[pos+1] if pos+1<len(times) else stop)
            phase,ks,kh,idle=parts[pos]
            assert phase in PHASES
            dt=z-t
            sums[phase]+=dt
            if ks=='unknown': sums['scheduler_unknown']+=dt
            if kh=='unknown': sums['helper_unknown']+=dt
            if ks=='ready': sums['sched_ready']+=dt
            if kh=='ready' and phase=='helper_start': sums['clock_helper_ready']+=dt
            if phase=='timer_overdue':
                sums['timer_overdue_'+ks]+=dt
                if idle:
                    sums['overdue_in_idle']+=dt
                    if idle[3]==0: sums['overdue_idle_timeout']+=dt
                    if idle[3]>0: sums['overdue_idle_credit']+=dt
                    if idle[1]-idle[0]>sums['longest_overdue_idle']:
                        sums['longest_overdue_idle']=idle[1]-idle[0]
                        sums['requested_idle_ms']=idle[2]
                        sums['idle_return']=idle[3]
            if phase=='actor_ready': sums['actor_ready_'+ks]+=dt
            if phase=='reply_delivery': sums['delivery_'+ks]+=dt
            pos+=1;t=z
        actual=rows[i]['issued']-rows[i-1]['issued']
        assert sum(sums[k] for k in PHASES)==stop-start
        result.append(dict(id=i,gap=actual,alignment_error=abs(stop-start-actual),
            endpoint_bracket=max(mapped[i][2]-mapped[i][1],mapped[i-1][2]-mapped[i-1][1]),
            calibration=max(c[2]-c[0] for c in cal),
            **{k:sums[k] for k in (*PHASES,'sched_ready','clock_helper_ready','scheduler_unknown','helper_unknown',
               'overdue_in_idle','overdue_idle_timeout','overdue_idle_credit','longest_overdue_idle','requested_idle_ms','idle_return',
               'timer_overdue_ready','timer_overdue_running','timer_overdue_sleep',
               'actor_ready_ready','actor_ready_running','delivery_ready','delivery_sleep')}))
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('directory',type=Path)
    p.add_argument('auditor',type=Path)
    args=p.parse_args()
    audit=runpy.run_path(str(args.auditor))['audit']
    result=[]
    for block in range(25):
        for policy in ['base','sender']:
            folder=args.directory/'trials'/f'{block}.{policy}'
            mode,rate,rows=audit(folder)
            assert (mode,rate,len(rows))==('split',450,480)
            result.extend(dict(block=block,policy=policy,**r) for r in timeline(folder,rows))
    with (args.directory/'gaps.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,result[0].keys());writer.writeheader();writer.writerows(result)
    for mode in ['base','sender']:
        rs=[r for r in result if r['block'] and r['policy']==mode]
        print(mode,len(rs),'gaps;',sum(r['gap']>=20_000_000 for r in rs),'at least 20 ms')
        for r in sorted(rs,key=lambda r:-r['gap'])[:5]:
            print(r['block'],r['id'],{k:round(r[k]/1e6,3) for k in ('gap',*PHASES,'sched_ready','clock_helper_ready')})
    print('largest endpoint bracket, alignment discrepancy and kernel calibration width (µs)',
          [round(max(r[k] for r in result)/1e3,2) for k in ('endpoint_bracket','alignment_error','calibration')])

if __name__=='__main__': main()
