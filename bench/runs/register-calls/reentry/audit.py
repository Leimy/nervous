"""Audit the paired trials; times are milliseconds per complete count."""
from collections import Counter
from pathlib import Path
from random import Random
from statistics import median

arms = {"before","batch","frame","after"}
answers = {"prime":22044,"parity":124999}
blocks = {j:{} for j in answers}
for line in Path("trials").read_text().splitlines():
    b, j, a, ns, dispatches, reductions, gc, result = line.split()
    assert j in answers and a in arms and int(ns)>0 and int(result)==answers[j]
    row = blocks[j].setdefault(int(b),{})
    assert a not in row and int(gc)==0
    row[a] = (int(ns)/1e6,int(dispatches),int(reductions))
otp = {j:{} for j in answers}
for line in Path("otp.log").read_text().splitlines():
    if line.startswith("OTP "):
        assert "jit schedulers 1" in line
        continue
    b, j, us, result = line.split()
    assert int(b) not in otp[j] and int(result)==answers[j] and int(us)>0
    otp[j][int(b)]=int(us)/1000

orders = Path("orders").read_text().splitlines()
assert len(orders)==len(set(orders))==24
for j, recorded in blocks.items():
    assert set(recorded)==set(otp[j])==set(range(25))
    assert all(set(row)==arms for row in recorded.values())
    stats = {sample[1:] for row in recorded.values() for sample in row.values()}
    assert len(stats)==1,(j,stats)
    rows=[recorded[b] for b in range(1,25)]
    assert [" ".join(row) for row in rows]==orders
    def ms(arm):
        return median(row[arm][0] for row in rows)
    native = [otp[j][b] for b in range(1,25)]
    e=median(native)
    old,new = ms("before"),ms("after")
    ds=[r["before"][0]-r["after"][0] for r in rows]
    def fraction(sample, native):
        b = median(r["before"][0] for r in sample)
        return 100*(b-median(r["after"][0] for r in sample))/(b-median(native))
    rng=Random(81)
    boots=sorted(fraction(rng.choices(rows,k=24),rng.choices(native,k=24)) for _ in range(3000))
    print(j, "medians ms", {k:round(ms(k),3) for k in sorted(arms)}, "OTP",round(e,3))
    print("scheduling", stats, "elapsed reduction %.2f%%" % (100*(1-new/old)),
          "speedup %.3fx" % (old/new), "paired saving %.3f ms" % median(ds),
          "wins",sum(d>0 for d in ds),"/ 24")
    print("gaps %.3f -> %.3f ms; closed %.1f%% [%.1f, %.1f]; ratio %.2f -> %.2f"
          % (old-e,new-e,fraction(rows,native),boots[74],boots[2924],old/e,new/e))

confirm = {j:{} for j in answers}
for line in Path("confirm.trials").read_text().splitlines():
    b,j,a,ns,d,r,gc,v = line.split()
    assert int(v)==answers[j] and int(gc)==0 and int(ns)>0
    assert (int(d),int(r))==blocks[j][int(b)][a][1:]
    row=confirm[j].setdefault(int(b),{})
    assert a not in row
    row[a]=int(ns)/1e6
native2={j:{} for j in answers}
for line in Path("otp-confirm.log").read_text().splitlines():
    if line.startswith("OTP "):
        assert "jit schedulers 1" in line
        continue
    b,j,us,v=line.split()
    assert int(v)==answers[j] and int(b) not in native2[j]
    native2[j][int(b)]=int(us)/1000
for j, rows in confirm.items():
    assert set(rows)==set(native2[j])==set(range(25))
    for b in range(1,25):
        assert list(rows[b])==(["before","after"] if b%2 else ["after","before"])
    old,new=[median(rows[b][a] for b in range(1,25)) for a in ("before","after")]
    erlang=median(native2[j][b] for b in range(1,25))
    print("confirmation",j,"before %.3f, after %.3f, OTP %.3f, gap closed %.1f%%"
          % (old,new,erlang,100*(old-new)/(old-erlang)),
          "wins",sum(rows[b]["before"]>rows[b]["after"] for b in range(1,25)),"/ 24")
