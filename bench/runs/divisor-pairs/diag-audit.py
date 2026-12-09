"""Reconcile prime-count's PC counters to ordinary trial division, including reductions."""
from collections import Counter
from pathlib import Path
import re
import sys

def require(condition, why):
    if not condition:
        raise ValueError(why)

def audit(path):
    upper = 250_000
    candidates = upper - 1
    primes = composites = continues = 0
    for n in range(2, upper + 1):
        d = 2
        while d*d <= n and n % d:
            continues += 1
            d += 1
        if d*d > n:
            primes += 1
        else:
            composites += 1
    require(primes == 22044 and primes + composites == candidates, "reference")
    text = path.read_text()
    batch = re.findall(r"^diag_batch (\d+) (\d+) (\d+) (\d+) (\d+)$", text, re.M)
    require(len(batch) == 1, "batch record")
    calls, steps, charge, extra, cost = map(int, batch[0])
    require(steps*cost+extra == charge and 0 < steps <= continues, "batch charges")
    reasons = {why: (int(count),int(zero)) for why,count,zero in
               re.findall(r"^diag_stops (budget|square|factor) (\d+) (\d+)$", text, re.M)}
    require(len(reasons) == 3 and sum(x[0] for x in reasons.values()) == calls
            and all(0 <= z <= n for n,z in reasons.values()), "batch exits")
    expected = {
        "count": [1,1,1,1,1,candidates+1,1,1] + [candidates]*8 + [1,0,0],
        "prime": [0,0,0,candidates,candidates,continues+candidates,continues+candidates,
                  primes,primes,continues+composites,continues+composites,composites,
                  composites,continues,continues,composites,candidates,0,0],
    }
    # Every complete batch iteration follows these six bytecode PCs. testgt
    # carries its second logical branch reduction, testeq charges visits.
    body = {5,6,9,10,13,14}
    ops = {"count":"testarity getelem getelem getelem loadk testgt move jump add loadk move move callregs add move recur return fail fail".split(),
           "prime":"testarity getelem getelem loadk loadk mul testgt move jump rem testeq move jump add recur move return fail fail".split()}
    seen = set()
    totals = {"prime":Counter(), "count":Counter()}
    for line in text.splitlines():
        if not line.startswith("diag_pc "):
            continue
        _, f, rawpc, op, *rest = line.split()
        pc = int(rawpc)
        fast, general, starts, pending = map(int, rest)
        key = f,pc
        require(key not in seen and ops[f][pc] == op and 0 <= pending <= starts, key)
        seen.add(key)
        batched = steps if f == "prime" and pc in body else 0
        require(fast + general + batched == expected[f][pc], (key,fast,general,batched,expected[f][pc]))
        totals[f].update(fast=fast,general=general,batched=batched,starts=starts)
    require(len(seen) == sum(map(len,expected.values())), "missing PCs")
    charges = sum(sum(n) for n in expected.values()) + expected["count"][5] + expected["prime"][6] + expected["prime"][10]//8
    stats = re.findall(r"^stats: dispatches (\d+), reductions (\d+) ",text,re.M)
    require(len(stats)==1 and int(stats[0][1])==charges==73238495, ("total reductions", charges))
    require(sum(t["starts"] for t in totals.values())==int(stats[0][0]), "scheduler entries")
    require(re.search(r"^stats: GC 0 collections, 0 failed;",text,re.M), "GC")
    print(f"{primes:,} primes, {composites:,} composites, {continues:,} continuing divisor steps")
    print(f"{steps:,}/{continues:,} continuing steps batched ({100*steps/continues:.2f}%), {charge:,} reductions including {extra:,} term-work charges")
    for why, (count,zero) in reasons.items():
        print(f"{why} ended {count:,} batches ({zero:,} with zero iterations)")
    # The exit check re-enters ordinary dispatch and recomputes the condition.
    print(f"{reasons['factor'][0]:,} remainder results observed at a batch's factor exit and left for ordinary bytecode")
    for f, t in totals.items():
        print(f"{f}: {t['general']:,} general instructions, {t['fast']:,} fast, {t['batched']:,} batched, {t['starts']:,} scheduler entries")
    print(f"all 38 PCs and {charges:,} reductions reconciled")

if __name__ == "__main__":
    audit(Path(sys.argv[1]))
