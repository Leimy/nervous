"""Audit the two interpreters × two saved-bytecode variants on limb or zombie."""
import argparse
from pathlib import Path
from statistics import median

ANSWERS = {"forest": "1242", "hill": "${126, 63}", "ring": "200000", "cpubound": "140000000"}
ARMS = (("stock", "base"), ("stock", "opt"), ("late", "base"), ("late", "opt"))
ARM_ORDERS = ((0, 1, 3, 2), (1, 2, 0, 3), (2, 3, 1, 0), (3, 0, 2, 1))
FULL_ORDERS = (
    ("forest", "hill", "cpubound", "ring"), ("hill", "ring", "forest", "cpubound"),
    ("ring", "cpubound", "hill", "forest"), ("cpubound", "forest", "ring", "hill"),
)
PUBLIC_ORDERS = (("hill", "ring", "cpubound"), ("ring", "cpubound", "hill"), ("cpubound", "hill", "ring"))


def audit(path, public):
    orders = PUBLIC_ORDERS if public else FULL_ORDERS
    workloads = [w for w in ANSWERS if not public or w != "forest"]
    sequence = [(0, w, *arm) for w in workloads for arm in ARMS]
    rounds = range(1, 4 * len(orders) + 1)
    for b in rounds:
        phase, slot = divmod(b - 1, len(orders))
        positions = ARM_ORDERS[(phase + slot) % 4]
        sequence.extend((b, w, *ARMS[pos]) for w in orders[slot] for pos in positions)

    elapsed, work, observed_order = {}, {}, []
    for num, line in enumerate(path.read_text().splitlines(), 1):
        b, w, vm, variant, ns, r, g, result = line.split(maxsplit=7)
        key = int(b), w, vm, variant
        counts = int(r), int(g)
        if (key in elapsed or int(ns) <= 0 or counts[0] <= 0 or counts[1] < 0 or
                ANSWERS.get(w) != result or work.setdefault((w, variant), counts) != counts):
            raise ValueError(f"invalid answer, work or timing in row {num}: {line}")
        observed_order.append(key)
        elapsed[key] = int(ns)
    if observed_order != sequence:
        raise ValueError("missing, extra, or misordered rows for the selected workload set")

    def compare(w, left, right):
        before = [elapsed[(b, w) + left] for b in rounds]
        after = [elapsed[(b, w) + right] for b in rounds]
        pct = [100 * (a / b - 1) for a, b in zip(after, before)]
        wins = sum(n < 0 for n in pct)
        return (f"{median(before)/1e6:.3f} -> {median(after)/1e6:.3f} ms, "
                f"{median(pct):+.2f}% paired elapsed ({min(pct):+.2f}..{max(pct):+.2f}), "
                f"faster {wins}/{len(pct)}")

    for w in workloads:
        (rb, gb), (ro, go) = work[w, "base"], work[w, "opt"]
        print(f"{w}: reductions {rb} -> {ro}, saved {rb-ro} ({100*(rb-ro)/rb:.2f}%); "
              f"collections {gb} -> {go}")
        for vm in ("stock", "late"):
            print(f"  {vm} base -> opt: {compare(w, (vm,'base'), (vm,'opt'))}")
        print(f"  stock base -> late opt: {compare(w, ARMS[0], ARMS[3])}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trials", type=Path)
    parser.add_argument("--public", action="store_true", help="expect only the three public workloads")
    args = parser.parse_args()
    audit(args.trials, args.public)
