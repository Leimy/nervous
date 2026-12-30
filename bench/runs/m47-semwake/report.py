"""python3 -B report.py <one or more directories containing logs/>"""
import csv
from itertools import permutations
from math import ceil
from pathlib import Path
import sys

modes = ("compute","yield","block")
probes = ("trace","plain")


def pct(xs, p=50):
    return sorted(xs)[ceil(p*len(xs)/100)-1] if xs else None


def write(name, rows):
    with open(name+".tsv","w") as f:
        w = csv.DictWriter(f,fieldnames=rows[0],delimiter="\t",lineterminator="\n")
        w.writeheader()
        w.writerows(rows)


def check(path, block, mode, probe, delays):
    lines = [line.split() for line in path.read_text().splitlines()]
    kind, op, num, seed, detail, pid, hz, _ = lines[0]
    n = int(num)
    assert (kind,op,int(seed),detail)==("run",mode,block,probe)
    assert n in (16,64) and int(pid)>0 and int(hz)>0
    assert lines[-1]==["complete",num] and lines[1][0]=="clock"
    samples, events = lines[2:2+n], lines[2+n:-1]
    assert all(x[0]=="event" for x in events)
    events = [(int(x[1]),int(x[2])) for x in events]
    if probe=="trace":
        a,b,c,d = map(int,lines[1][2:])
        start,stop = [t for code,t in events if code==13]
        assert a<=start<=b<c<=stop<=d, (path,"clock mismatch")
    else:
        assert not events
    previous = 0
    results = []
    for i,s in enumerate(samples):
        assert s[0]=="sample" and int(s[1])==i
        delay,arm,post,resumed,after,ack = map(int,s[2:])
        assert delays.setdefault((block,i),delay)==delay
        assert previous<=arm<=post<=resumed<=ack, (path,i,"clock order")
        assert (after==0 if mode=="block" else post<after<=ack)
        previous = resumed
        row = dict(total=(resumed-post)/1000, work=(after-post)/1000 if after else None,
                   late=int(after>0 and resumed>after), ready=None, dispatch=None,
                   tail=None, readybin=None, phase=None, status="plain")
        if probe=="trace":
            chain = [(code,t) for code,t in events if arm<=t<=resumed and code!=13]
            row["status"] = "incomplete"
            # Limit dispatch percentiles to waits confirmed asleep before
            # the post with one unambiguous Sleep -> Ready -> Run sequence.
            if [k for k,t in chain]==[5,4,3]:
                sleep,ready,run = [t for k,t in chain]
                if sleep<=post<=ready<=run<=resumed:
                    row.update(status="ok", ready=(ready-post)/1000,
                               dispatch=(run-ready)/1000, tail=(resumed-run)/1000,
                               readybin=ready//1000000%10, phase=run//1000000%10)
                else:
                    row["status"] = "overlap"
        results.append(row)
    return results


def stats(host, mode, results):
    traced, plain = results["trace"], results["plain"]
    clean = [s for s in traced if s["status"]=="ok"]
    assert len(traced)==len(plain) and clean
    waits = [s["dispatch"] for s in clean]
    work = [s["work"] for s in traced if s["work"] is not None]
    return dict(host=host, mode=mode, n=len(traced), valid=len(clean),
                ready50=pct([s["ready"] for s in clean]),
                dispatch50=pct(waits),dispatch95=pct(waits,95),dispatch99=pct(waits,99),
                over1ms=sum(x>=1000 for x in waits),
                return50=pct([s["tail"] for s in clean]),
                total50=pct([s["total"] for s in traced]),
                total99=pct([s["total"] for s in traced],99),
                plain50=pct([s["total"] for s in plain]),
                plain99=pct([s["total"] for s in plain],99),
                work50=pct(work),work_min=min(work,default=None),
                after_work=sum(s["late"] for s in traced))


def main(paths):
    delays, summary, details, phases = {}, [], [], []
    for root in paths:
        logs = root/"logs" if (root/"logs").exists() else root
        host = (logs/"host").read_text().split()[0]
        blocks = len(list(logs.glob("*-compute-trace")))
        assert blocks in (1,12)
        if (root/"run.log").exists():
            done = [l.split() for l in (root/"run.log").read_text().splitlines()]
            assert done[-1]==["complete",host]
            assert [l[:3] for l in done[:-1]]==[["done",host,str(i+1)] for i in range(blocks)]
            if blocks==12:
                assert sorted(l[3] for l in done[:-1])==sorted("".join(x) for x in permutations("cyb") for _ in range(2))
        for mode in modes:
            allruns = {probe:[] for probe in probes}
            for block in range(1,blocks+1):
                results = {}
                for probe in probes:
                    path = logs/f"{block}-{mode}-{probe}"
                    results[probe] = check(path,block,mode,probe,delays)
                    assert len(results[probe])==(16 if blocks==1 else 64)
                    allruns[probe].extend(results[probe])
                details.append(dict(block=block,**stats(host,mode,results)))
            summary.append(stats(host,mode,allruns))
            for ms in range(10):
                phases.append(dict(host=host,mode=mode,ms=ms,
                    ready=sum(x["readybin"]==ms for x in allruns["trace"]),
                    run=sum(x["phase"]==ms for x in allruns["trace"])))
    write("semwake",summary)
    write("semwake-blocks",details)
    write("semwake-phase",phases)


if __name__=="__main__":
    if len(sys.argv)<2 or not __debug__:
        sys.exit(__doc__)
    main([Path(s) for s in sys.argv[1:]])
