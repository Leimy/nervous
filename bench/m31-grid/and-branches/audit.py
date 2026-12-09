from pathlib import Path
from statistics import median

rows = {}
for line in Path("limb.trials").read_text().splitlines():
    b, mode, arm, ns, reductions, collections, answer = line.split()
    key = int(b), mode, arm
    assert key not in rows and int(answer) == 1242
    assert min(int(ns), int(reductions), int(collections)) > 0
    rows[key] = (int(ns)/1e6, int(reductions), int(collections))
assert rows.keys() == {(b,m,a) for b in range(13) for m in ("input","prepared") for a in ("before","after")}
native = {}
for line in Path("otp.trials").read_text().splitlines():
    b, mode, ns, answer = line.split()
    if int(b)>0 and mode=="full":
        assert int(b) not in native and int(answer)==1242 and int(ns)>0
        native[int(b)] = int(ns)/1e6
assert native.keys() == set(range(1,13))
for mode in ("prepared","input"):
    values = {}
    for a in ("before","after"):
        samples=[rows[b,mode,a] for b in range(1,13)]
        values[a]=[s[0] for s in samples]
        print(mode,a, *(median(col) for col in zip(*samples)))
    before,after=values["before"],values["after"]
    saves=[100*(1-y/x) for x,y in zip(before,after)]
    print("paired", round(median(saves),2),"%",sum(s>0 for s in saves),"/12",
          "order medians",round(median(saves[::2]),2),round(median(saves[1::2]),2))
    if mode=="prepared":
        e=median(native.values())
        print("native ms",round(e,3),"ratios",round(median(before)/e,2),round(median(after)/e,2),
              "fraction of elapsed gap closed",round((median(before)-median(after))/(median(before)-e)*100,2),"%")
