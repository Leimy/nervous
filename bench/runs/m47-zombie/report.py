"""python3 -B report.py [--legacy] <limb output dir> <zombie output dir>"""
import csv,struct,sys
from bisect import bisect_left,bisect_right
from collections import defaultdict, Counter
from math import ceil
from pathlib import Path
from statistics import median

jobs = dict(folds=6444023808, builds=65536, services=202113024)
orders = ["124","241","412","421","214","142"]
fixed, blocks = {}, []
chains = defaultdict(list)
marked = defaultdict(list)
outcomes = defaultdict(Counter)


def emit(name, rows):
    with open(name+".tsv","w") as f:
        w = csv.DictWriter(f, list(rows[0]), delimiter="\t", lineterminator="\n")
        w.writeheader()
        for row in rows:
            w.writerow({k:round(v,6) if isinstance(v,float) else v for k,v in row.items()})


def pct(xs, p):
    return sorted(xs)[ceil(p*len(xs)/100)-1] if xs else None


def trace(path, lines, pids, windows, key):
    total, peak, mono = next(map(int,x[1:]) for x in lines if x[0]=="trace")
    assert mono==(key[0]=="limb") and 0<peak<16384
    buf = path.with_suffix(".bin").read_bytes()
    lanes = []
    pos = 0
    for x in lines:
        if x[0]!="lane": continue
        lane, pid, n, a,b,c,d = map(int,x[1:])
        assert lane==len(lanes) and pid==pids[lane] and n==windows[lane][7]
        spans = list(struct.iter_unpack("<qq",buf[pos:pos+16*n]))
        pos += 16*n
        sources = buf[pos:pos+n]
        pos += n
        lanes.append((pid,spans,sources,(a,b,c,d)))
    assert len(lanes)==key[2] and len(buf)-pos==16*total
    events = defaultdict(list)
    for pid,kind,t in struct.iter_unpack("<IIq",buf[pos:]):
        events[pid].append((t,kind))
    missing = 0
    for pid,spans,sources,(a,b,c,d) in lanes:
        es = sorted(events[pid])
        stamps = [t for t,kind in es if kind==13]
        assert a<=b<c<=d and all(a<=t<=b or c<=t<=d for t in stamps), (path,stamps,a,b,c,d)
        missing_here = int(not any(a<=t<=b for t in stamps))+int(not any(c<=t<=d for t in stamps))
        missing += missing_here
        times = [t for t,kind in es]
        prev = b
        for (begin,end),why in zip(spans,sources):
            assert prev<=begin<=end<=c,(path,begin,end)
            prev=end
            seq = es[bisect_left(times,begin):bisect_right(times,end)]
            source = {6:"thief",7:"owner",8:"stop"}[why]
            k = (*key,source)
            codes = [x[1] for x in seq]
            if codes==[5,4,3]:
                ready,run = seq[1][0],seq[2][0]
                chains[k].append((run-ready)/1000)
                if not missing_here:
                    marked[k].append((run-ready)/1000)
                outcomes[k]["complete"]+=1
            elif not codes: outcomes[k]["no_events"]+=1
            else: outcomes[k]["other"]+=1
    return peak,missing


def validate(root, first):
    host,arch = (root/"host").read_text().split()[:2]
    assert (host,arch) in [("zombie","amd64"),("limb","arm64")]
    assert (root/"many.nvb").read_bytes()==first
    assert (root/"orders").read_text().splitlines()==[
        f"done {i} {o}" for i,o in enumerate(orders,1)]+[f"complete {host} full"]
    checks=(root/"checks").read_text().splitlines()
    assert len(checks)==4 and checks[0].startswith("ok - forced stall") and checks[2].startswith("ok - slow run")
    assert checks[-1]=="built "+host
    log=(root/"watch.log").read_text().splitlines()
    n=4 if len(orders)==1 else 16
    expected=[]
    for i,order in enumerate(orders,1):
        for p in order:
            for jit in ("01" if i%2 else "10"):
                detail="01" if i%2 else "10"
                if p=="1" or (jit=="1" and host=="zombie" and legacy): detail="0"
                for level in detail:
                    for job in jobs: expected.append(f"{i}-{p}-{jit}-{level}-{job}")
    assert log[::4]==expected and len(log)==4*len(expected),(root,len(log))
    for tag,config,end,resets in zip(log[::4],log[1::4],log[2::4],log[3::4]):
        block,p,jit,level,job=tag.split("-")
        block,p,jit,level=map(int,(block,p,jit,level))
        f=config.split()
        assert f[0]=="root" and f[2:]==["idle_ms","3000","mode","normal","job",job,"waves",str(n)]
        e=end.split()
        assert e[:2]==["end","elapsed_ms"] and e[4::6]==list("0123") and e[6]==f[1]
        assert resets.split()[0]=="resets" and int(resets.split()[1])>=0
        pids=list(map(int,e[6::6]))
        work=list(map(int,e[8::6]))
        assert len(set(pids[:p]))==p and min(pids[:p])>0 and not any(pids[p:]+work[p:])
        path=root/"logs"/tag
        lines=[x.split() for x in path.read_text().splitlines() if x]
        waves=[x for x in lines if x[0]==str(p)]
        assert len(waves)==n
        dt=[]
        for i,x in enumerate(waves):
            assert x[1]==job and int(x[2])==i and int(x[3])>0 and int(x[4])==jobs[job]
            dt.append(int(x[3]))
        def records(tag):
            return [list(map(int,x[1:])) for x in lines if x[0]==tag]
        (raw,gc,turns,sends,steals,empty), = records("totals")
        assert raw==sum(work) and sends==n*(4112 if job=="services" else 16)
        assert fixed.setdefault(job,raw-3*empty)==raw-3*empty
        windows,audit = records("window"),records("audit")
        assert [x[0] for x in windows]==[x[0] for x in audit]==list(range(p))
        assert all(x[1]==0 and x[2]==windows[0][2] and 0<=x[6]<=x[5] for x in windows)
        assert sum(x[-1] for x in windows)==steals
        claims,gates,waits,posts,interrupts=list(map(sum,zip(*audit)))[1:]
        assert waits==posts and interrupts==0 and (p==1 or claims>=gates*(p+1)>0)
        native,=[int(x[7]) for x in lines if x[:3]==["stats:","loop","JIT"]]
        workers=[x for x in lines if x[:3]==["stats:","JIT","worker"]]
        assert (native>0)==(jit==1 and (p==1 or host=="limb" or not legacy)), (path,native)
        if p>1 and native:
            assert [int(x[3]) for x in workers]==list(range(p))
            assert sum(int(x[6]) for x in workers)==native
            for x in workers:
                assert 0<=int(x[10])<=int(x[8])<=int(x[4])
        else:
            assert not workers
        wall=max(x[4] for x in windows)-min(x[3] for x in windows)
        cpu=sum(x[5] for x in windows)/wall
        assert 0.0<cpu<=p*1.01
        peak,miss=trace(path,lines,pids,windows,(host,job,p,jit)) if level else (0,0)
        blocks.append(dict(host=host,job=job,p=p,jit=jit,trace=level,block=block,
            waves=n,warm=n-3,warm_ns=sum(dt[3:]),total_ns=sum(dt),median_ns=median(dt[3:]),
            cycles=wall,busy=sum(x[5] for x in windows),cores=cpu,
            kernel_cores=sum(x[6] for x in windows)/wall,reductions=raw,
            adjusted=raw-3*empty,native=native,steals=steals,lock_handoffs=waits,
            active=sum(int(x[4])>0 for x in workers) if p>1 else int(native>0),
            migrations=sum(int(x[8]) for x in workers),
            migrated_resumes=sum(int(x[10]) for x in workers),
            sem=sum(x[7] for x in windows),max_share=max(work)/raw,
            dispatches=turns,collections=gc,sends=sends,peak=peak,missing_markers=miss))


def summarize():
    rows=[]
    rates={}
    for host in ["limb","zombie"]:
        for jit in [0,1]:
            for job in jobs:
                for p in (1,2,4):
                    sel=[r for r in blocks if (r["host"],r["jit"],r["job"],r["p"],r["trace"])==(host,jit,job,p,0)]
                    assert len(sel)==len(orders)
                    def total(k):return sum(x[k] for x in sel)
                    speed=total("warm")*1e9/total("warm_ns")
                    rates[host,jit,job,p]=speed
                    cores=total("busy")/total("cycles")
                    rows.append(dict(host=host,job=job,jit=jit,p=p,native_pct=100*total("native")/total("reductions"),
                        waves_s=speed,vs_one=speed/rates[host,jit,job,1],cores=cores,
                        kernel=median(x["kernel_cores"] for x in sel),
                        all_waves_s=total("waves")*1e9/total("total_ns"),
                        median_ms=median(r["median_ns"] for r in sel)/1e6,
                        busiest_pct=100*median(r["max_share"] for r in sel),
                        steals_wave=total("steals")/total("waves"),
                        handoffs_wave=total("lock_handoffs")/total("waves")))
    emit("scaling",rows)
    rows=[]
    for k,v in sorted(outcomes.items()):
        host,job,p,jit,source=k
        xs=chains[k]
        rows.append(dict(host=host,job=job,p=p,jit=jit,source=source,paired=len(xs),
                         no_events=v["no_events"],other=v["other"],
                         us50=pct(xs,50),us95=pct(xs,95),us99=pct(xs,99),
                         ms1=sum(x>=1000 for x in xs),marked=len(marked[k]),
                         marked_us50=pct(marked[k],50),marked_us99=pct(marked[k],99)))
    emit("dispatch",rows)
    emit("blocks",blocks)
    print(fixed, len(blocks),"runs",sum(r["waves"] for r in blocks),"waves",
          sum(map(len,chains.values())),"paired",sum(r["missing_markers"] for r in blocks),"missing markers")


if __name__=="__main__":
    legacy = sys.argv[1:2]==["--legacy"]
    if legacy: del sys.argv[1]
    if len(sys.argv)!=3 or not __debug__:sys.exit(__doc__)
    if len((Path(sys.argv[1])/"orders").read_text().splitlines())==2:
        orders=orders[:1]
    first=(Path(sys.argv[1])/"many.nvb").read_bytes()
    for arg in sys.argv[1:]:validate(Path(arg),first)
    summarize()
