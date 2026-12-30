"""python3 report.py [--watched] /path/to/logs. Checks are mandatory."""
from pathlib import Path
import csv
import sys

expected = dict(folds=6444023808, builds=65536, services=202113024)
groups = dict(s1=("folds",180), s2=("services",160), s3=("folds",120),
              s4=("builds",90), w1=("folds",80), w2=("services",56),
              w3=("builds",35), r1=("folds",100))


def progress(root):
    """Match every completed supervisor sample to its driver totals."""
    lines=(root.parent/"watch.log").read_text().splitlines()
    runs={}
    assert len(lines)%4==0
    for offset in range(0,len(lines),4):
        name,config,end,count=[s.split() for s in lines[offset:offset+4]]
        group,i=name
        job=groups[group][0]
        assert config[0]=="root" and config[2]=="idle_ms"
        assert config[4:]==["mode","normal","job",job,"waves","100"]
        assert end[:2]==["end","elapsed_ms"] and count[0]=="resets"
        pids=end[6::6]
        assert len(set(pids))==4 and pids[0]==config[1] and min(map(int,pids))>0
        assert end[4::6]==["0","1","2","3"] and len(end)==27
        key=group,int(i)
        assert key not in runs
        runs[key]=sum(map(int,end[8::6])),int(end[2]),int(count[1]),int(config[3])
    return runs


def analyze(root, watched=False):
    fixed, rows = {}, []
    samples=progress(root) if watched else {}
    for group,(job,n) in groups.items():
        if watched and not group.startswith("w"):
            continue
        data = root/group
        if group=="r1" and not data.exists():
            continue
        assert len(list(data.iterdir()))==n
        counts = [0]*5
        observed = group.startswith("w")
        dispatches = steals = 0
        slow=resets=max_ms=0
        for i in range(1,n+1):
            src = data/str(i)
            answers, workers, totals, audit, native = [], [], [], [], []
            for line in src.read_text().splitlines():
                f = line.split()
                if not f:
                    continue
                if f[0]=="4":
                    assert f[1]==job and int(f[2])==len(answers) and int(f[3])>0
                    answers.append(int(f[4]))
                elif f[0]=="totals":
                    totals.append(list(map(int,f[1:])))
                elif f[0]=="audit":
                    audit.append(list(map(int,f[1:])))
                elif f[:3]==["stats:","JIT","worker"]:
                    assert int(f[3])==len(workers)
                    workers.append(int(f[6]))
                elif f[:3]==["stats:","loop","JIT"]:
                    native.append(int(f[7]))
            assert answers==[expected[job]]*100 and len(totals)==1,src
            assert len(workers)==4 and native==[sum(workers)] and sum(workers)>0
            raw,gc,turns,sends,moves,empty=totals[0]
            assert sends==(411200 if job=="services" else 1600)
            assert fixed.setdefault(job,raw-3*empty)==raw-3*empty
            if watched:
                reductions,elapsed,changes,limit=samples.pop((group,i))
                assert reductions==raw and changes>=0 and elapsed>0,src
                slow+=elapsed>limit
                resets+=changes
                max_ms=max(max_ms,elapsed)
            dispatches+=turns
            steals+=moves
            assert [a[0] for a in audit]==(list(range(4)) if observed else [])
            if observed:
                sums=[sum(a[k] for a in audit) for k in range(1,6)]
                assert sums[0]>=5*sums[1]>0 and sums[2]==sums[3]
                counts=[a+b for a,b in zip(counts,sums)]
        rows.append([group,job,n,n*100,dispatches,steals,fixed[job]]+
                    (counts if observed else [""]*5))
        if watched:
            rows[-1].extend([slow,resets,max_ms])
    assert not samples
    with open("watchdog.tsv" if watched else "checks.tsv","w") as out:
        writer=csv.writer(out,delimiter="\t",lineterminator="\n")
        writer.writerow("group job runs waves dispatches steals adjusted_reductions_per_run claims gates waits posts interrupted".split()+
                        (["longer_than_limit","progress_samples","max_ms"] if watched else []))
        writer.writerows(rows)


if __name__=="__main__":
    watched = len(sys.argv)==3 and sys.argv[1]=="--watched"
    if (len(sys.argv)!=2 and not watched) or not __debug__:
        sys.exit(__doc__)
    analyze(Path(sys.argv[-1]), watched)
