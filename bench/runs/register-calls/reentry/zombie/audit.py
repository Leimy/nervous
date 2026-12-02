"""Audit zombie against the published limb series; pass the limb report directory."""
from pathlib import Path
from statistics import median
import sys

jobs = {"prime": (22044, 73238, 73238495), "parity": (124999, 3500, 3499996)}
arms = {"before", "after", "frame", "batch"}

def load(path, orders, confirmation):
    rows = {job: {} for job in jobs}
    for line in path.read_text().splitlines():
        block, job, arm, ns, dispatches, reductions, gc, answer = line.split()
        want, ds, rs = jobs[job]
        assert (int(answer), int(dispatches), int(reductions), int(gc)) == (want, ds, rs, 0)
        b = rows[job].setdefault(int(block), {})
        assert arm not in b and int(ns) > 0
        b[arm] = int(ns)/1e6
    for blocks in rows.values():
        assert set(blocks) == set(range(25))
        for n, b in blocks.items():
            if confirmation:
                expected = ["before","after"] if n == 0 or n%2 else ["after","before"]
                assert list(b) == expected
            else:
                assert set(b) == arms and (n == 0 or list(b) == orders[n-1])
    return rows

def audit(zombie, limb, job):
    def med(records, arm):
        return median(records[n][arm] for n in range(1,25))
    before,after = [med(zombie, k) for k in ("before","after")]
    saved = [zombie[n]["before"]-zombie[n]["after"] for n in range(1,25)]
    base, proto = [med(limb,k) for k in ("before","after")]
    print(job, "medians ms", {k:round(med(zombie,k),3) for k in zombie[0]})
    print("  zombie %.3fx, %.2f%% less elapsed, paired saving %.3f ms, %d/24 wins"
          % (before/after,100*(1-after/before),median(saved),sum(x>0 for x in saved)))
    print("  limb   %.3fx, %.2f%% less elapsed" % (base/proto,100*(1-proto/base)))

if __name__ == "__main__":
    limb = Path(sys.argv[1])
    orders = [s.split() for s in (limb/"orders").read_text().splitlines()]
    assert len(orders) == 24 and len({tuple(o) for o in orders}) == 24
    assert Path("modules.sha1").read_bytes() == (limb/"modules.sha1").read_bytes()
    for name,confirmation in [("trials",False),("confirm.trials",True)]:
        z = load(Path(name),orders,confirmation)
        l = load(limb/name,orders,confirmation)
        print(name)
        for job in jobs:
            audit(z[job],l[job],job)
    def coverage(file):
        out = {}
        for s in file.read_text().splitlines():
            j, a, *rest = s.split()
            assert (j,a) not in out and len(rest)==5
            out[j,a] = tuple(map(int,rest))
        assert set(out) == {(j,a) for j in jobs for a in arms}
        return out
    zc, lc = coverage(Path("coverage")), coverage(limb/"coverage")
    for job in jobs:
        print(job, "general dispatches and batched iterations",
              {a:(zc[job,a][0],zc[job,a][-1]) for a in ("before","frame","batch","after")})
    print("coverage identical across architectures:", zc == lc)
