"""Check map benchmark answers and compare matched blocks of warm actors."""
import csv
import sys
from pathlib import Path
from statistics import median

answers = {"asc": 0, "desc": 4096, "mixed": 8390656, "replace": 5241856,
           "full": 6444023808, "off": 0}
cases = ("old", "new")
blocks = range(12)


def report(path):
    times, work = {}, {}
    with path.open() as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            host, task, case = row["host"], row["task"], row["case"]
            block = int(row["block"])
            key = host, task, case
            pair = key + (block,)
            if case not in cases or block not in blocks or pair in times:
                raise ValueError(f"unexpected or repeated trial {pair}")
            if int(row["answer"]) != answers[task]:
                raise ValueError(f"wrong result {pair}")
            if task == "off" and int(row["process_native"]) != 0:
                raise ValueError(f"compiled reductions with JIT off {pair}")
            costs = tuple(int(row[f]) for f in
                          ("reductions", "dispatches", "collections", "stack_words"))
            if work.setdefault(key, costs) != costs:
                raise ValueError(f"inconsistent scheduler or memory counts {pair}")
            warm = [int(row[f"warm{i}_ns"]) for i in range(1, 5)]
            if min(warm) <= 0 or int(row["first_ns"]) <= 0:
                raise ValueError(f"invalid timing {pair}")
            times[pair] = warm
    if not times:
        raise ValueError(f"empty input {path}")
    print(path.name)
    print("host task old_ms new_ms saved_pct wins/12 old_stack new_stack")
    for host in sorted({k[0] for k in work}):
        for task in answers:
            old, new = [[times[host, task, case, b] for b in blocks] for case in cases]
            a, b = [median(t for group in series for t in group) / 1e6
                    for series in (old, new)]
            wins = sum(median(x) > median(y) for x, y in zip(old, new))
            print(host, task, f"{a:.3f} {b:.3f} {100*(1-b/a):.2f} {wins}/12",
                  *(work[host, task, c][-1] for c in cases))


if __name__ == "__main__":
    for name in sys.argv[1:] or [Path(__file__).with_name("trials.tsv")]:
        report(Path(name))
