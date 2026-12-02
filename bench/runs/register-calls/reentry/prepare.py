"""Prepare controls from baseline and prototype lib/exec.c, and counterbalance orders."""
from itertools import permutations
from pathlib import Path
from random import Random

cut = "static int\nrun(NvExec *e, uvlong quantum)"
def split(name):
    text = Path(name).read_text()
    assert text.count(cut) == 1
    return text.split(cut)

before, after = split("before.c"), split("after.c")
assert before[0] != after[0] and before[1] != after[1]
Path("frame.c").write_text(before[0] + cut + after[1])
Path("batch.c").write_text(after[0] + cut + before[1])
orders = list(permutations(["before", "frame", "batch", "after"]))
Random(912).shuffle(orders)
Path("orders").write_text("".join(" ".join(row)+"\n" for row in orders))
