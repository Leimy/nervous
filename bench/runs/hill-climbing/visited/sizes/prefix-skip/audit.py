#!/usr/bin/env python3
"""Audit matched guest runs and compute median within-block savings in ms."""
from pathlib import Path
from itertools import permutations
from statistics import median

mods = ["avl","byteseen","bitseen"]
for n in (128,256):
    rows={}
    seq={}
    for line in Path(f"trials-{n}").read_text().splitlines():
        w=line.split()
        if w[0]=="run":
            _,size,block,exe,mod,ver=w
            b=int(block)
            assert int(size)==n and (b,exe,mod,ver) not in rows
            row=rows[b,exe,mod,ver]={}
            seq.setdefault((b,exe),[]).append((mod,ver))
        elif w[0]=="elapsed":
            row["ms"]=int(w[1])/1e6
            row["ticks"]=int(w[2])
        elif w[0]=="collector":
            row["measured_gc"],row["gc_ticks"]=map(int,w[1:])
        elif w[0]=="bucket":
            row[w[1]]=tuple(map(int,w[2:]))
        elif w[:2]==["stats:","GC"]:
            assert w[4:6]==["0","failed;"]
            row["collections"]=int(w[2])
        elif w[:2]==["stats:","dispatches"]:
            row["reductions"]=int(w[4])
    assert len(rows)==72
    checks=Path(f"before-{n}.sha1").read_text()
    assert checks==Path(f"after-{n}.sha1").read_text()
    assert len(checks.splitlines())==4 and len({s.split()[0] for s in checks.splitlines()[1:]})==1
    cells=n*n
    visits=4*n*(n-1)-2
    expected=dict(read=1,locateget=cells+1,searchget=visits+cells,neighbors=cells-1,
                  queue=2*cells+1,seenget=visits,seenput=cells)
    for exe in ("baseline","diagnostic"):
        orders=[]
        for b in range(1,7):
            order=seq[b,exe]
            names=tuple(m for m,_ in order[::2])
            orders.append(names)
            versions=("before","after") if b%2 else ("after","before")
            assert order==[(m,v) for m in names for v in versions]
        assert set(orders)==set(permutations(mods))
    print(f"\n{n} x {n}. End-to-end ms; baseline before, after, median paired saving, paired % saved, wins/6")
    for m in mods:
        pairs=[(rows[b,"baseline",m,"before"]["ms"], rows[b,"baseline",m,"after"]["ms"]) for b in range(1,7)]
        print(m, *(f"{median(x):.2f}" for x in zip(*pairs)), f"{median(x-y for x,y in pairs):.2f}",
              f"{median(100*(x-y)/x for x,y in pairs):.2f}",sum(y<x for x,y in pairs))
    print("Diagnostic before / after / median paired saving; ms except collection count")
    for m in mods:
        for ver in ("before","after"):
            states={(r["reductions"],r["collections"]) for (b,e,mod,v),r in rows.items() if mod==m and v==ver}
            assert len(states)==1, states
        data={}
        for b in range(1,7):
            for v in ("before","after"):
                r=rows[b,"diagnostic",m,v]
                assert r["collections"]==r["measured_gc"]
                for key,num in expected.items(): assert r[key][:2]==(num,num),(n,m,v,key,r[key])
                unit=r["ms"]/r["ticks"]
                data[b,v]=dict(visited=r["seenget"][2]*unit,
                    grid=(r["locateget"][2]+r["searchget"][2])*unit,
                    insert=r["seenput"][2]*unit, gc=r["gc_ticks"]*unit, count=r["collections"])
                data[b,v]["alllookups"]=data[b,v]["visited"]+data[b,v]["grid"]
        for key in ("visited","grid","alllookups","insert","gc","count"):
            pairs=[(data[b,"before"][key],data[b,"after"][key]) for b in range(1,7)]
            print(m,key, *(f"{median(x):.2f}" for x in zip(*pairs)), f"{median(x-y for x,y in pairs):.2f}")

    print("Fixed new executor, original vs recompiled modules: before, after, median paired ms saved, wins/6")
    control={}
    for line in Path(f"control-{n}").read_text().splitlines():
        w=line.split()
        if w[0]=="run":
            _,size,b,exe,m,v=w
            key=(int(b),m,v)
            assert int(size)==n and exe=="baseline" and key not in control
            reference=rows[int(b),exe,m,v]
            control[key]={}
        elif w[0]=="elapsed": control[key]["ms"]=int(w[1])/1e6
        elif w[:2]==["stats:","GC"]:
            assert int(w[2])==reference["collections"] and w[4:6]==["0","failed;"]
            control[key]["gc_ok"]=True
        elif w[:2]==["stats:","dispatches"]:
            assert int(w[4])==reference["reductions"]
            control[key]["work_ok"]=True
    assert len(control)==36 and all(r["gc_ok"] and r["work_ok"] for r in control.values())
    for m in mods:
        pairs=[(control[b,m,"before"]["ms"], control[b,m,"after"]["ms"]) for b in range(1,7)]
        print(m,*(f"{median(x):.2f}" for x in zip(*pairs)),f"{median(x-y for x,y in pairs):.2f}",sum(y<x for x,y in pairs))
