from pathlib import Path
import statistics as st, re, math
p=Path(__file__).parent
keys="ring10 ring1000 ringup wait1000 wait10000 sieve cpu".split()
def counts(s):
    return [line.split(", ")[0:2] if line.startswith("stats: messages") else line for line in s.splitlines() if line.startswith(("stats: messages","stats: processes","stats: dispatches","stats: GC","stats: sched ","stats: atoms","stats: locks"))]
for key in keys:
    times=[[],[]]; diffs=[]
    for i in range(1,7):
        logs=[(p/f"{key}.{i}.{v}.log").read_text() for v in ("pre","post")]
        assert counts(logs[0])==counts(logs[1]),(key,i,counts(logs[0]),counts(logs[1]))
        ts=[float(re.search(r"wall ([\d.]+)s",s)[1]) for s in logs]
        for a,t in zip(times,ts): a.append(t)
        diffs.append(100*(ts[1]/ts[0]-1))
        for v in ("pre","post"):
            if key=="sieve":
                expect=[str(n) for n in range(2,5001) if all(n%d for d in range(2,math.isqrt(n)+1))]+["'ok"]
                assert (p/f"{key}.{i}.{v}.out").read_text().splitlines()==expect
    print(key,*[round(st.median(a),4) for a in times],*[round(f(diffs),2) for f in (st.median,min,max)],sum(x>0 for x in diffs))
