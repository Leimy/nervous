"""Audit all paired observations; report times in milliseconds per count."""
from collections import Counter
from itertools import permutations, product
from pathlib import Path
from random import Random
from statistics import median

def read(path, native):
    blocks = {}
    for line in Path(path).read_text().splitlines():
        if line.startswith("OTP "):
            assert native and "jit schedulers 1" in line
            continue
        i, name, value, *extra = line.split()
        block = blocks.setdefault(int(i), {})
        assert name not in block and int(value) > 0
        assert int(extra[-1]) == (249999 if name == "outer" else 124999)
        if not native:
            assert len(extra) == 4 and int(extra[2]) == 0
        block[name] = (int(value) / (1000 if native else 1e6), tuple(map(int,extra[:-1])))
    assert set(blocks) == set(range(49))
    arms = set(blocks.pop(0))
    assert len(arms) == (3 if native else 24)
    assert all(set(row) == arms for row in blocks.values())
    rows = list(blocks.values())
    if native:
        assert set(Counter(tuple(row) for row in rows).values()) == {8}
    else:
        assert [list(row) for row in rows] == [s.split() for s in Path("orders").read_text().splitlines()]
        for group in [rows[:24],rows[24:]]:
            assert all(len({list(row)[p] for row in group}) == 24 for p in range(24))
            transitions = Counter(pair for row in group for pair in zip(row, list(row)[1:]))
            assert len(transitions) == 24*23 and set(transitions.values()) == {1}
        for row in rows:
            matched = [row[k][1] for k in ["called","f1111","fastmarks","entrymark","exitmark"]]
            assert len(set(matched)) == 1
        for name in arms:
            assert len({row[name][1] for row in rows}) == 1
    return rows

def medians(rows):
    return {k: median(row[k][0] for row in rows) for k in rows[0]}

factors = ["staging", "entry constants", "divisor load", "boundaries"]
orders = list(permutations(range(4)))
def ledger(g, e):
    parts = {"excess call/frame": (g["called"]-g["f1111"])-(e["called"]-e["flat"])}
    parts.update(dict.fromkeys(factors, 0.0))
    for order in orders:
        bits = list("1111")
        for i in order:
            before = g["f"+"".join(bits)]
            bits[i] = "0"
            parts[factors[i]] += (before-g["f"+"".join(bits)])/24
    parts["parity above outer"] = (g["f0000"]-g["outer"])-(e["flat"]-e["outer"])
    parts["outer"] = g["outer"]-e["outer"]
    assert abs(sum(parts.values()) - (g["called"]-e["called"])) < 1e-8
    return parts

guest, native = read("trials",False), read("otp.log",True)
g,e = map(medians,[guest,native])
effects = ledger(g,e)
rng = Random(812)
boot = {k:[] for k in effects}
for _ in range(3000):
    # Preserve all within-block comparisons and sample the machines independently.
    est = ledger(medians(rng.choices(guest,k=48)), medians(rng.choices(native,k=48)))
    for k,v in est.items():
        boot[k].append(v)
for name in sorted(g):
    print(f"guest {name:16} {g[name]:8.3f}", *guest[0][name][1])
for name in sorted(e):
    print(f"erlang {name:15} {e[name]:8.3f}")
gap = g["called"]-e["called"]
print(f"elapsed gap {gap:.3f}")
for name,v in effects.items():
    a = sorted(boot[name])
    print(f"{name:21} {v:7.3f}  {100*v/gap:5.1f}%  [{a[74]:.3f}, {a[2924]:.3f}]")
for first,last in [("f1111","fastmarks"),("entrymark","fastmarks"),("exitmark","fastmarks"),
                   ("fastmarks","f1110"),("called","called_nodead"),
                   ("called_nodead","called_adjacent"),("called_adjacent","called_min")]:
    delta = [b[first][0]-b[last][0] for b in guest]
    print(f"{first} - {last} paired {median(delta):.3f} ms; {sum(d>0 for d in delta)}/48 positive")
