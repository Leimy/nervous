"""From an empty host directory, python3 -B report.py PATH_TO_CAPTURE"""
import csv
from math import ceil
from pathlib import Path
import sys

names = dict(a="free", b="free-yield", c="same", d="same-yield",
             e="split", f="split-yield", g="split-hot", h="free-watch")


def pct(xs, p=50):
    xs = sorted(xs)
    return xs[ceil(p*len(xs)/100)-1] if xs else None


def write(path, rows):
    with open(path+".tsv", "w") as f:
        w = csv.DictWriter(f, fieldnames=rows[0], delimiter="\t", lineterminator="\n")
        w.writeheader()
        w.writerows(rows)


def read(path, block, key, src, dst, n, delays):
    lines = [x.split() for x in path.read_text().splitlines()]
    op = "yield" if key in "bdf" else {"g":"hot", "h":"watch"}.get(key, "compute")
    p, w = (-1, -1) if key in "abh" else (src, src if key in "cd" else dst)
    assert lines[0][:6] == ["run", op, str(n), str(block), str(p), str(w)], path
    assert lines[1][0]=="clock" and lines[-1]==["complete", str(n)]
    events = lines[2+n*11:-1]
    assert all(e[0]=="event" and e[1] in ("p","w") for e in events)
    ev = [(who, int(k), int(t)) for _,who,k,t in events]
    a,b,c,d = map(int, lines[1][1:])
    start, stop = [t for who,k,t in ev if who=="w" and k==13]
    assert a<=start<=b<c<=stop<=d, (path, "clock")
    prev = 0
    for i in range(n):
        base = 2+i*11
        sample = lines[base]
        assert sample[:2]==["sample",str(i)]
        (delay, last, poster, queued, affinity, cpu, arm, posting, post, seen,
         returned, checked, after, awake, parked) = map(int, sample[2:])
        assert delays.setdefault((block,i),delay)==delay
        assert prev<=arm<=posting<=post<=returned<=checked and post<=seen<after
        prev = returned
        assert 0<=cpu<10 and 0<=last<10 and 0<=poster<10
        assert p<0 or (poster==p and cpu==last==w)
        assert (0<awake<parked and parked>=post) if key=="g" else awake==parked==0
        stats = []
        for j,line in enumerate(lines[base+1:base+11]):
            assert line[:2]==["cpu",str(j)]
            stats.append(tuple(map(int,line[2:])))
        cs,irq,calls,idle,quiet = stats[cpu]
        spare = sum(s[0]==s[2]==0 and s[3]>=95 for j,s in enumerate(stats)
                    if j!=poster and j!=cpu)
        row = dict(block=block, mode=names[key], sample=i, status="chain",
                   previous=last, poster=poster, cpu=cpu, affinity=None,
                   dispatch=None, toready=None, total=(returned-post)/1000,
                   before_end=None, dest_cs=cs, dest_irq=irq, dest_calls=calls,
                   dest_idle=idle, spare=spare, poster_cs=stats[poster][0],
                   noirq_us=None, lastgap_us=None, helper_early=None,
                   helper_to_run=None, phase=None, ready_ns=None, run_ns=None, poster_out=None)
        chain = sorted((t,k) for who,k,t in ev if who=="w" and arm<=t<=checked and k!=13)
        if [k for t,k in chain]==[5,4,3]:
            sleep, ready, run = [t for t,k in chain]
            if not sleep<=post<=ready<=run<=returned:
                row["status"] = "timing"
            elif any(who=="p" and posting<=t<ready for who,k,t in ev):
                row["status"] = "poster"
            else:
                row.update(status="ok", dispatch=(run-ready)/1000,
                           toready=(ready-post)/1000, before_end=int(run<after),
                           phase=run//1000000%10, ready_ns=ready, run_ns=run,
                           poster_out=int(any(who=="p" and ready<=t<run for who,k,t in ev)))
                if queued and ready<=seen<run:
                    assert -1<=affinity<10 and (w<0 or affinity==w)
                    row["affinity"] = affinity
                if ready<=quiet<=run:
                    row.update(noirq_us=(quiet-ready)/1000, lastgap_us=(run-quiet)/1000)
                if awake:
                    row.update(helper_early=int(awake<post), helper_to_run=(run-parked)/1000)
        yield row


def stats(mode, rows):
    ok = [r for r in rows if r["status"]=="ok"]
    assert ok
    xs = [r["dispatch"] for r in ok]
    remote = [r for r in ok if r["cpu"]!=r["poster"]]
    idle = [r for r in remote if r["dest_cs"]==0]
    sole = [r for r in idle if r["dest_irq"]==1]
    queued = [r for r in ok if r["affinity"] is not None]
    watch = [r for r in idle if r["mode"]=="free-watch" and r["dispatch"]>=1000]
    gap = [r["lastgap_us"] for r in watch if r["lastgap_us"] is not None]
    hot = [r for r in ok if r["helper_early"]]
    return dict(mode=mode, n=len(rows), valid=len(ok), ready50=pct(r["toready"] for r in ok),
                us50=pct(xs), us95=pct(xs,95), us99=pct(xs,99), ms1=sum(x>=1000 for x in xs),
                prev_local=sum(r["previous"]==r["poster"] for r in ok),
                queued=len(queued), aff_local=sum(r["affinity"]==r["poster"] for r in queued),
                aff_clear=sum(r["affinity"]==-1 for r in queued),
                aff_prev=sum(r["affinity"]==r["previous"] for r in queued),
                remote=len(remote), remote_no_cs=len(idle), remote_no_cs_one_irq=len(sole),
                no_cs_us50=pct(r["dispatch"] for r in idle),
                before_end=sum(r["before_end"] for r in ok),
                spare50=pct(r["spare"] for r in ok),
                total50=pct(r["total"] for r in rows),
                irq1=sum(r["dest_irq"]==1 for r in ok),
                prev_same=sum(r["cpu"]==r["previous"] for r in ok),
                phase67=sum(r["phase"] in (6,7) for r in ok),
                watch_slow=len(watch), watch_seen=len(gap),
                gap50=pct(gap), gap_max=max(gap,default=None),
                quiet_pct=round(100*sum(r["noirq_us"] or 0 for r in watch)
                                /sum(r["dispatch"] for r in watch),3) if watch else None,
                hot_early=len(hot), hot_after=sum(r["helper_to_run"]>=0 for r in hot),
                hot_us50=pct(r["helper_to_run"] for r in hot))


def main(root):
    logs = root/"logs"
    assert len((logs/"host").read_text().splitlines())==11
    orders = [x.split() for x in (logs/"order").read_text().splitlines()]
    assert len(orders) in (1,8)
    if len(orders)==8:
        for col in zip(*(x[2] for x in orders)):
            assert sorted(col)==sorted(names)
    n = 64 if len(orders)==8 else 8
    rows, blocks, delays = [], [], {}
    for block, (done, b, order, src, dst) in enumerate(orders,1):
        assert done=="done" and int(b)==block and sorted(order)==sorted(names) and src!=dst
        for k, mode in names.items():
            samples = list(read(logs/f"{b}-{k}",block,k,int(src),int(dst),n,delays))
            blocks.append(dict(block=block, src=src, dst=dst, **stats(mode,samples)))
            rows.extend(samples)
    summary = []
    for mode in names.values():
        samples = [r for r in rows if r["mode"]==mode]
        summary.append(stats(mode,samples))
    slow = [r for r in rows if r["mode"]=="free" and r["status"]=="ok" and r["dispatch"]>=1000]
    if slow:
        summary.append(stats("free-ge1ms",slow))
    write("placement",summary)
    write("placement-blocks",blocks)
    write("samples",rows)


if __name__=="__main__":
    if len(sys.argv)!=2 or not __debug__:
        sys.exit(__doc__)
    main(Path(sys.argv[1]))
