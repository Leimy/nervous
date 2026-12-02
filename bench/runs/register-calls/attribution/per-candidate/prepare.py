"""Generate and counterbalance scratch controls for the 249,999-candidate parity count."""
from hashlib import sha1
from itertools import product
from pathlib import Path
from random import Random
import re

source = Path("stock.nvb").read_bytes()
assert sha1(source).hexdigest() == "fcecc8e7da91b5ce39b10d14c24086d847e03cb7"
stock = source.decode()
arms = []

def function(module, name, nreg, lines):
    labels, instructions = {}, []
    for line in lines:
        if line.startswith("@"):
            labels[line] = str(len(instructions))
        else:
            instructions.append(line)
    ops = [" ".join(labels.get(t, t) for t in op.split()) for op in instructions]
    body = "\n".join(f"{i}: {op}" for i, op in enumerate(ops))
    text = f"func {name} {nreg}\n{body}\nend"
    result, n = re.subn(rf"(?ms)^func {name} \d+\n.*?^end$", text, module)
    assert n == 1
    return result

def save(name, module):
    Path(name + ".nvb").write_text(module)
    arms.append(name)

def parity_call(dead):
    ops = ["testarity 0 2 @fail", "getelem 1 0 0", "getelem 2 0 1"]
    if dead:
        ops += ["loadk 3 0", "loadk 4 1"]
    return function(stock, "prime", 10, ops + ["rem 6 1 2", "return 6", "@fail", "fail 2"])

def inline(staging, dead, reload, boundary, markers=None, outer=False):
    # Without an invariant divisor, use exactly the earlier inline layout.
    # With one, retain X5=2 across recur and use X6 for the next candidate.
    nxt, divisor, keep = (5, 6, 4) if reload else (6, 5, 5)
    ops = ["testarity 0 3 @badarity", "getelem 1 0 0", "getelem 2 0 1",
           "getelem 3 0 2", "loadk 4 0"]
    if not reload:
        ops += ["loadk 5 3"]
    ops += ["@head", "testgt 1 2 @body", "move 5 3", "jump @return",
            "@body", f"add {nxt} 1 4"]
    if reload:
        ops += ["loadk 6 3"]
    if staging:
        ops += ["move 7 1", f"move 8 {divisor}"]
    marks = markers if markers is not None else (("nop","nop") if boundary else ("",""))
    if marks[0]:
        ops.append(marks[0])
    if dead:
        ops += ["loadk 9 0", "loadk 10 1"]
    if not outer:
        ops += ["rem 12 7 8" if staging else f"rem 12 1 {divisor}"]
    if marks[1]:
        ops.append(marks[1])
    ops += ["add 3 3 4" if outer else "add 3 3 12", f"move 1 {nxt}",
            f"recur @head {keep}", "@return", "return 5", "fail 2", "@badarity", "fail 2"]
    return function(stock, "count", 16, ops)

for bits in product((0,1), repeat=4):
    save("f" + "".join(map(str,bits)), inline(*bits))
save("called", parity_call(True))
save("called_nodead", parity_call(False))

def direct_call(reload):
    # Move Hi once on entry. X1 and X2 then serve directly as the contiguous
    # argument window for callregs. The callee copies them into its own frame.
    ops = ["testarity 0 3 @badarity", "getelem 1 0 0", "getelem 2 0 1",
           "getelem 3 0 2", "move 5 2", "loadk 4 0", "loadk 2 3", "@head",
           "testgt 1 5 @body", "move 7 3", "jump @return", "@body", "add 6 1 4"]
    if reload:
        ops += ["loadk 2 3"]
    ops += ["callregs 10 4 1 2", "add 3 3 10", "move 1 6", "recur @head 5",
            "@return", "return 7", "fail 2", "@badarity", "fail 2"]
    return function(parity_call(False), "count", 12, ops)

save("called_adjacent", direct_call(True))
save("called_min", direct_call(False))
# Equal opcode and reduction counts. A self-move can stay in smallrun.
for name, entry, leave in [("fastmarks",False,False), ("entrymark",True,False),
                          ("exitmark",False,True)]:
    save(name, inline(1,1,1,0,("nop" if entry else "move 1 1",
                                "nop" if leave else "move 1 1")))
save("outer", inline(0,0,0,0,outer=True))
assert len(arms) == 24
for arm, digest in [("called","9379c0c9804e4597d8eb38e943009bf41754f204"),
                    ("f1111","a1b4155f67b2a0b9906eca9faf1ad5903233882a")]:
    assert sha1(Path(arm+".nvb").read_bytes()).hexdigest() == digest

# Even Williams design. Every arm occupies each position and follows
# every other arm once within each complete set of 24 measured blocks.
rng = Random(9317)
orders = []
for group in range(2):
    seq = arms.copy()
    rng.shuffle(seq)
    pattern = [0] + [i for pair in zip(range(1,13),range(23,11,-1)) for i in pair][:-1]
    assert sorted(pattern) == list(range(24))
    blocks = [[seq[(x+j)%24] for x in pattern] for j in range(24)]
    rng.shuffle(blocks)
    orders.extend(blocks)
Path("orders").write_text("".join(" ".join(row)+"\n" for row in orders))
