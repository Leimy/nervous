#!/usr/bin/env python3
"""Read guest records in the current directory. Elapsed times are guest ms."""
from pathlib import Path
from statistics import mean, median, quantiles

def read(name):
    rows = {}
    for line in Path(name+".trials").read_text().splitlines():
        w=line.split()
        if w[0]=="run":
            _,series,b,variant=w
            key=(int(b),variant)
            assert key not in rows and series==name
            r=rows[key]={}
        elif w[0]=="elapsed":
            r["ms"]=int(w[1])/1e6
            r["ticks"]=int(w[2])
        elif w[0]=="collector":
            r["measured"],r["gc_ticks"]=map(int,w[1:])
        elif w[0]=="bucket":
            r[w[1]]=tuple(map(int,w[2:]))
        elif w[:2]==["stats:","dispatches"]:
            r["reductions"]=int(w[4])
            r["dispatches"]=int(w[2].strip(","))
        elif w[:2]==["stats:","GC"]:
            r["collections"]=int(w[2])
            assert w[4:6]==["0","failed;"]
    work={(r["dispatches"],r["reductions"],r["collections"]) for r in rows.values()}
    assert len(work)==1
    if name!="map": assert work=={(331849,326801988,6618)}
    return rows

def pairs(rows,left,right,n,key="ms"):
    return [(rows[b,left][key],rows[b,right][key]) for b in range(1,n+1)]

def describe(p):
    delta=[y-x for x,y in p]
    lo,_,hi=quantiles(delta,n=4,method="inclusive")
    return (f"median {median(x for x,y in p):.2f} -> {median(y for x,y in p):.2f}; "
            f"paired delta {median(delta):+.2f} ms [{lo:+.2f}, {hi:+.2f}] IQR; "
            f"{median(100*(y/x-1) for x,y in p):+.2f}%; slower {sum(d>0 for d in delta)}/{len(p)}")

for name,n in [("production",12),("diagnostic",8)]:
    rows=read(name)
    assert len(rows)==2*n
    p=pairs(rows,"left","right",n)
    print(name,describe(p))
    print("paired delta by old-first / new-first order",
          *(round(median(y-x for x,y in part),2) for part in (p[::2],p[1::2])))
    if name=="diagnostic":
        counts=dict(read=1,locateget=65537,searchget=326654,neighbors=65535,
                    queue=131073,seenget=261118,seenput=65536)
        for r in rows.values():
            assert r["collections"]==r["measured"]
            unit=r["ms"]/r["ticks"]
            for k,count in counts.items():
                assert r[k][:2]==(count,count),(k,r[k])
                r[k]=r[k][2]*unit
            r["grid"]=r["locateget"]+r["searchget"]
            r["gc"]=r["gc_ticks"]*unit
            r["other"]=r["ms"]-sum(r[k] for k in counts)-r["gc"]
        print("diagnostic category, old mean, new mean, mean paired delta ms")
        for k in ("seenput","grid","seenget","neighbors","queue","read","gc","other","ms"):
            p=pairs(rows,"left","right",n,k)
            print(k,*(f"{mean(v):.2f}" for v in zip(*p)),f"{mean(y-x for x,y in p):+.2f}")

if Path("factor.trials").exists():
    rows=read("factor")
    assert len(rows)==32
    for x,y in [("oldexec","newexec"),("oldexec","helper"),("oldexec","skip"),
                ("helper","newexec"),("skip","newexec")]:
        print("common-link",x,y,describe(pairs(rows,x,y,8)))
if Path("map.trials").exists():
    rows=read("map")
    assert len(rows)==16
    print("map only",describe(pairs(rows,"before","after",8)))
    r=rows[1,"before"]
    print("map dispatches, reductions, collections",r["dispatches"],r["reductions"],r["collections"])
