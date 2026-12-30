"""Verify and partition a guarded ARM64 scheduler residency capture."""
from bisect import bisect_right
from collections import Counter, defaultdict
from itertools import permutations
from pathlib import Path
from math import ceil
import csv
import struct
import sys

jobs = {"folds": 6444023808, "services": 202113024}
span = struct.Struct("<QIIiI")
event = struct.Struct("<IIq")
groups = ("idle", "gate", "shard", "unlock")


def emit(name, rows):
    with open(name+".tsv","w") as out:
        writer = csv.DictWriter(out, fieldnames=rows[0], delimiter="\t", lineterminator="\n")
        writer.writeheader()
        for row in rows:
            writer.writerow({k:round(x,6) if isinstance(x,float) else x for k,x in row.items()})


def monitor(root):
    lines = (root/"watch.log").read_text().splitlines()
    assert len(lines) in (24, 12*24)
    runs, order = {}, defaultdict(str)
    for i in range(0, len(lines), 4):
        tag, config, end, resets = lines[i:i+4]
        block, job, mode = tag.split("-")
        order[int(block),job] += mode
        setup = config.split()
        assert setup[0]=="root" and setup[2:]==["idle_ms","3000","mode","normal","job",job,"waves","100"]
        f = end.split()
        assert len(f)==27 and f[:2]==["end","elapsed_ms"] and f[4::6]==list("0123")
        assert f[6]==setup[1] and len(set(f[6::6]))==4 and resets.split()[0]=="resets"
        assert tag not in runs
        runs[tag] = list(map(int,f[6::6])), sum(map(int,f[8::6]))
    blocks = len(runs)//6
    for b in range(1,blocks+1):
        assert order[b,"folds"] == order[b,"services"]
    if blocks==12:
        assert sorted(order.values())==sorted("".join(t) for t in permutations("012") for _ in range(4))
    return runs


def readrun(path, expected, fixed, wakes):
    block, job, mode = path.name.split("-")
    detail = int(mode)
    lines = [l.split() for l in path.read_text().splitlines()]
    def records(name):
        return [list(map(int,f[1:])) for f in lines if f and f[0]==name]
    answers = [f for f in lines if f and f[0]=="4"]
    assert len(answers)==100
    for i,f in enumerate(answers):
        assert f[1]==job and int(f[2])==i and int(f[3])>0 and int(f[4])==jobs[job]
    pid, work = expected
    (raw,gc,turns,sends,moves,empty), = records("totals")
    assert sends==(411200 if job=="services" else 1600) and raw==work
    assert fixed.setdefault(job,raw-3*empty)==raw-3*empty
    workers = [f for f in lines if f[:3]==["stats:","JIT","worker"]]
    assert [int(f[3]) for f in workers]==list(range(4))
    native, = [int(f[7]) for f in lines if f[:3]==["stats:","loop","JIT"]]
    assert sum(int(f[6]) for f in workers)==native>0
    windows, audit = records("window"), records("audit")
    assert [x[0] for x in windows]==[x[0] for x in audit]==list(range(4))
    assert all(x[1]==0 and x[2]==windows[0][2] and 0<=x[6]<=x[5] for x in windows)
    assert sum(x[-1] for x in windows)==moves
    claims,gates,waits,posts,interrupts = list(map(sum,zip(*audit)))[1:]
    assert claims>=gates*5>0 and waits==posts and interrupts==0
    (level,count,peak), = records("probe")
    assert detail==level and peak<16384
    hz = windows[0][2]
    wall = max(x[4] for x in windows)-min(x[3] for x in windows)
    ticks = Counter(cpu=sum(x[5] for x in windows), sys=sum(x[6] for x in windows))
    ticks["edges"] = 4*wall-sum(x[4]-x[3] for x in windows)
    counts = Counter(handoffs=waits, sem=sum(x[7] for x in windows), steals=moves)
    if detail:
        rawdata = path.with_suffix(".bin").read_bytes()
        lanes, pos = [], 0
        for i, ident, n in records("lane"):
            assert i==len(lanes) and ident==pid[i]
            end = pos+n*span.size
            lane = list(span.iter_unpack(rawdata[pos:end]))
            actions = Counter(x[3] for x in lane)
            assert actions[0]==windows[i][7]
            assert sum(actions[a] for a in range(1,6))==audit[i][3]
            assert sum(actions[-a] for a in range(1,6))==audit[i][4]
            lanes.append(lane)
            pos = end
        assert len(lanes)==4 and len(rawdata)==pos+count*event.size
        sources, grants = partition(lanes,ticks,counts)
        if detail==2:
            trace(event.iter_unpack(rawdata[pos:]),records("anchor"),pid,windows,lanes,ticks,counts,sources,grants,wakes[job])
            counts["events"]=count
        else:
            assert count==0
    return job,level,hz,wall,sum(int(f[3]) for f in answers),ticks,counts,peak


def category(action):
    return "idle" if action==0 else "unlock" if action<0 else "gate" if action==1 else "shard"


def partition(lanes, t, n):
    # Reused QLp slots are released only after both parties entered.
    # The earlier participant waits for the later one. No matching by
    # return order, which need not be FIFO.
    tags = defaultdict(list)
    grants = {}
    posts = [[] for _ in lanes]
    for lane in lanes:
        for record in lane:
            a = record[3]
            if a>=6:
                posts[record[4]].append((record[0],a))
            elif a:
                tags[record[4]].append(record)

    def charge(record, published, why):
        start,elapsed,kcost,a,key = record
        assert published <= start+elapsed
        g = category(a)
        # Time inside each syscall includes its execution. Remove kernel
        # cycles before estimating the off-CPU portion after publication.
        off = max(0,elapsed-kcost)
        before = min(off, max(0,published-start))
        t[g] += off
        t[g+"_before"] += before
        t[g+"_after"] += off-before
        t[g+"_cost"] += min(elapsed,kcost)
        n[g+"_calls"] += 1
        if not a:
            source = {6:"thief",7:"owner",8:"stop"}[why]
            n[source] += 1
            t[source+"_before"] += before
            t[source+"_after"] += off-before

    for records in tags.values():
        assert len(records)%2==0
        records.sort()
        for x,y in zip(records[::2],records[1::2]):
            assert x[3]==-y[3]
            if x[0]!=y[0]:
                grants[x[0],x[3],x[4]] = y[0]
            charge(x,y[0],0)
            charge(y,x[0],0)
    sources = [[] for _ in lanes]
    for lane, signals, labels in zip(lanes, posts, sources):
        signals.sort()
        # The only extra signals are unconditional shutdown credits.
        for v in lane:
            if v[3]==0:
                assert signals
                post,why = signals.pop(0)
                charge(v,post,why)
                labels.append((why,post))
        assert all(a==8 for _,a in signals)
    assert n["idle_calls"]==n["sem"] and n["gate_calls"]+n["shard_calls"]==n["handoffs"]
    return sources, grants


def trace(events, anchors, pids, windows, lanes, t, n, sources, grants, wakes):
    (c0,_,u0),(c1,_,u1) = anchors
    assert c1>c0 and u1>u0
    times = [[] for _ in pids]
    for pid,code,ns in events:
        at = c0+round((ns-u0)*(c1-c0)/(u1-u0))
        times[pids.index(pid)].append((at,code))
    for lane,events,window,labels in zip(lanes,times,windows,sources):
        starts = [x[0] for x in lane]
        assert all(a<=b for a,b in zip(starts,starts[1:]))
        seq = sorted(events)
        times_only = [v for v,_ in seq]
        # A kernel trace is not lossless. Restrict source-specific
        # percentiles to single, complete Sleep -> Ready -> Run chains.
        # Report the estimate for missing Run events separately.
        idle = [x for x in lane if x[3]==0]
        assert len(idle)==len(labels)
        for (start,dt,k,_,_),(why,posted) in zip(idle,labels):
            a = bisect_right(times_only,start-1)
            b = bisect_right(times_only,start+dt)
            codes = [e for _,e in seq[a:b]]
            if codes==[5,4]:
                n["missing_run"] += 1
                t["missing"] += max(0,start+dt-seq[a+1][0]-k)
            if codes==[5,4,3]:
                sleep,ready,run = times_only[a:b]
                hz = window[2]
                wakes[why].append(((ready-sleep)*1e6/hz, (ready-posted)*1e6/hz,
                                   (run-ready)*1e6/hz, (start+dt-run)*1e6/hz,
                                   ready*1000//hz%10,run*1000//hz%10))
        n["unpaired_ready"] += sum(c==4 for _,c in seq)
        n["unpaired_run"] += sum(c==3 for _,c in seq)
        for (begin,code),(end,nextcode) in zip(seq,seq[1:]):
            if code==4 and nextcode==3:
                n["unpaired_ready"] -= 1
                n["unpaired_run"] -= 1
            if (code,nextcode) not in ((4,3),(5,4)):
                continue
            begin,end = max(window[3],begin),min(window[4],end)
            if end<=begin:
                continue
            k = bisect_right(starts,begin)-1
            g = "other"
            if k>=0:
                start,dt,_,action,key = lane[k]
                if end<=start+dt and action<6:
                    g = category(action)
                    if code==4 and action:
                        # A process can be preempted before its partner arrives.
                        # Charge any such overlap only to the ready queue.
                        grant = grants.get((start,action,key),start)
                        t["overlap"] += max(0,min(end,grant)-begin)
            kind = "ready" if code==4 else "sleep"
            t[kind+"_"+g] += end-begin
            n[kind+"_pairs"] += 1


def summarize(job,mode,wall,work,t,n,peak,runs):
    # wall and all durations in seconds. Report fractions as core equivalents.
    row = dict(job=job,detail=mode,runs=runs,wall_s=wall,waves_s=100*runs/work,
               cpu=t["cpu"]/wall, kernel=t["sys"]/wall, edges=t["edges"]/wall)
    row.update({g:t[g]/wall for g in groups})
    row["residual"] = 4-row["cpu"]-row["edges"]-sum(row[g] for g in groups) if mode else None
    for g in groups:
        for suffix in ("_before","_after","_cost"):
            row[g+suffix] = t[g+suffix]/wall
    for g in (*groups,"other"):
        row["ready_"+g] = t["ready_"+g]/wall
    row["ready"] = sum(row["ready_"+g] for g in (*groups,"other"))
    row["sleep"] = t["sleep_idle"]/wall
    row["lock_wait"] = sum(t[g+"_before"] for g in ("gate","shard","unlock"))/wall
    row["overlap"] = t["overlap"]/wall
    row["lock_wait"] -= row["overlap"]
    row["missing_run_est"] = t["missing"]/wall
    row["missing_run_n"] = n["missing_run"]
    if mode==2:
        row["remainder"] = 4-sum(row[k] for k in ("cpu","sleep","lock_wait","ready","missing_run_est"))
    else:
        row["remainder"] = None
    for g in ("thief","owner","stop"):
        row[g+"_n"] = n[g]
        for s in ("_before","_after"):
            row[g+s] = t[g+s]/wall
    for k in ("handoffs","sem","steals","gate_calls","shard_calls","events","ready_pairs",
              "sleep_pairs","unpaired_ready","unpaired_run"):
        row[k]=n[k]
    row["ring_peak"] = peak
    if mode<2:
        for k in list(row):
            if k.startswith(("ready","unpaired","missing_run")) or k in (
                    "overlap","sleep","sleep_pairs","ring_peak","events"):
                row[k] = None
    if not mode:
        for k in list(row):
            if k in groups or k.startswith(("thief_","owner_","stop_","shard_","gate_","idle_","unlock_","lock_")):
                row[k] = None
    return row


def main(root):
    observed = monitor(root)
    wakes = defaultdict(lambda: defaultdict(list))
    rows, totals, fixed = [], {}, {}
    for tag,expected in observed.items():
        job,mode,hz,wall,ns,ticks,n,peak = readrun(root/"logs"/tag,expected,fixed,wakes)
        t = Counter({k:v/hz for k,v in ticks.items()})
        rows.append(dict(block=tag.split("-")[0],**summarize(job,mode,wall/hz,ns/1e9,t,n,peak,1)))
        x = totals.setdefault((job,mode), [0,0,Counter(),Counter(),0,0])
        x[0]+=wall/hz
        x[1]+=ns/1e9
        x[2].update(t)
        x[3].update(n)
        x[4]=max(x[4],peak)
        x[5]+=1
    percentiles, phases = [], []
    for job,by_source in wakes.items():
        for code,name in ((6,"thief"),(7,"owner"),(8,"stop")):
            values = by_source[code]
            if not values:
                continue
            r = dict(job=job,source=name,n=len(values))
            for idx,key in enumerate(("sleep","post_to_ready","ready_to_run","run_to_return")):
                data = sorted(x[idx] for x in values)
                for percent in (50,95,99):
                    r[key+str(percent)] = data[ceil(len(data)*percent/100)-1]
            percentiles.append(r)
            for ms in range(10):
                phases.append(dict(job=job,source=name,ms=ms,
                                   ready=sum(x[4]==ms for x in values),
                                   run=sum(x[5]==ms for x in values)))
    emit("wakes",percentiles)
    emit("phase",phases)
    emit("residency-blocks",rows)
    emit("residency",[summarize(*key,*totals[key]) for key in sorted(totals)])
    print(len(rows),"runs,",sum(x["handoffs"] for x in rows),"lock handoffs,",fixed)


if __name__=="__main__":
    if not __debug__ or len(sys.argv)!=2:
        sys.exit(__doc__)
    main(Path(sys.argv[1]))
