"""Check the full matched series and print elapsed-time comparisons."""
import argparse
from pathlib import Path
from statistics import median


# These totals are independent observations from the frozen module's earlier
# native limb runs. Work and answers must be identical on every VM.
EXPECTED = {
    "pad": (560000081, 0, "140000000"),
    "after": (560000081, 0, "140000000"),
    "hill": (10986852, 563, "${126, 63}"),
    "forest": (39745555, 2053, "1242"),
    "ring": (4020288, 24442, "200000"),
}
PHASE_ARMS = (("pad", "stock"), ("after", "stock"), ("pad", "candidate"), ("after", "candidate"))
WILLIAMS = ((0, 1, 3, 2), (1, 2, 0, 3), (2, 3, 1, 0), (3, 0, 2, 1))
WORKLOADS = ("phase", "hill", "forest", "ring")
ROTATIONS = (0, 0, 1, 2, 3, 1, 2, 3, 0, 2, 3, 0, 1)
ROUNDS = range(1, 13)


def expected_keys():
    for rnd, rotation in enumerate(ROTATIONS):
        order = WORKLOADS[rotation:] + WORKLOADS[:rotation]
        for workload in order:
            if workload == "phase":
                for pos in WILLIAMS[max(0, rnd - 1) % 4]:
                    yield (rnd, *PHASE_ARMS[pos])
            else:
                vms = ("stock", "candidate") if rnd == 0 or rnd % 2 else ("candidate", "stock")
                for vm in vms:
                    yield rnd, workload, vm


def audit(path):
    elapsed = {}
    for n, line in enumerate(path.read_text().splitlines(), 1):
        rnd, workload, vm, ns, reds, gc, answer = line.split(maxsplit=6)
        key = int(rnd), workload, vm
        if (key in elapsed or int(ns) <= 0
                or EXPECTED.get(workload) != (int(reds), int(gc), answer)):
            raise ValueError(f"row {n} has duplicate key or incorrect timing, work or result: {line}")
        elapsed[key] = int(ns) / 1e6
    if list(elapsed) != list(expected_keys()):
        raise ValueError("missing, extra or misordered rows")

    def times(arm):
        return [elapsed[(rnd,) + arm] for rnd in ROUNDS]

    def comparison(start, end):
        before, after = times(start), times(end)
        changes = [100 * (a / b - 1) for a, b in zip(after, before)]
        return (f"{median(before):.3f} -> {median(after):.3f} ms; "
                f"paired time {median(changes):+.2f}% ({min(changes):+.2f}..{max(changes):+.2f}); "
                f"faster {sum(delta < 0 for delta in changes)}/{len(changes)}")

    for vm in ("stock", "candidate"):
        print(f"{vm} before-call -> after-call: {comparison(('pad', vm), ('after', vm))}")
    for workload in EXPECTED:
        print(f"{workload} stock -> candidate: {comparison((workload, 'stock'), (workload, 'candidate'))}")
    # Compare the signed phase gaps within a round, then summarize the paired
    # difference. This also reveals a candidate that merely slows the fast arm.
    stock = [p - a for p, a in zip(times(("pad", "stock")), times(("after", "stock")))]
    candidate = [p - a for p, a in zip(times(("pad", "candidate")), times(("after", "candidate")))]
    change = [s - c for s, c in zip(stock, candidate)]
    print(f"before-minus-after gap: stock {median(stock):+.3f} ms, candidate {median(candidate):+.3f} ms; "
          f"median paired gap reduction {median(change):+.3f} ms")
    print(f"validated {len(elapsed)} trials including warmups, exact answers, reductions and collections")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trials", type=Path)
    audit(parser.parse_args().trials)

