"""Check the prime-count trial series and compare the three native CLIs."""
import argparse
from itertools import permutations
from pathlib import Path
from statistics import median


def audit(path):
    order = {}
    times = {}
    for n, line in enumerate(path.read_text().splitlines(), 1):
        rnd, arm, ns, reductions, gc, failures, answer = line.split()
        key = (int(rnd), arm)
        if key in times or int(ns) <= 0 or (reductions, gc, failures, answer) != ("73238495", "0", "0", "22044"):
            raise ValueError(f"invalid timing, work, answer, or duplicate key at row {n}: {line}")
        order.setdefault(key[0], []).append(arm)
        times[key] = int(ns) / 1e6
    arms = ("stock", "broad", "narrow")
    rounds = range(1, 13)
    if list(times) != [(r, a) for r in range(13) for a in order.get(r, ())]:
        raise ValueError("rounds are missing, out of order, or interleaved")
    if tuple(order.get(0, ())) != arms:
        raise ValueError("incorrect warmup")
    ordered = [tuple(order.get(r, ())) for r in rounds]
    first = [arms[i:] + arms[:i] for i in range(3)]
    sequence = first + [p[::-1] for p in first]
    if ordered != sequence * 2 or set(sequence) != set(permutations(arms)):
        raise ValueError("missing, extra, or misordered timed trials")

    for src, dst in (("stock", "broad"), ("stock", "narrow"), ("broad", "narrow")):
        before = [times[r, src] for r in rounds]
        after = [times[r, dst] for r in rounds]
        pct = [100 * (a / b - 1) for b, a in zip(before, after)]
        print(f"{src} -> {dst}: {median(before):.3f} -> {median(after):.3f} ms; "
              f"paired time {median(pct):+.2f}% ({min(pct):+.2f}..{max(pct):+.2f}); "
              f"faster {sum(p < 0 for p in pct)}/{len(pct)}")
    print(f"validated {len(times)} trials including warmups, answer 22044, "
          "73238495 reductions, zero collections and zero failures")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trials", type=Path)
    audit(parser.parse_args().trials)

