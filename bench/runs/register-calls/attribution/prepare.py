"""Generate measurement-only bytecode from the hashed register-call fixture."""
from pathlib import Path
from itertools import permutations
from hashlib import sha1
import re

source = Path("stock.nvb").read_bytes()
assert sha1(source).hexdigest() == "fcecc8e7da91b5ce39b10d14c24086d847e03cb7"
source = source.decode()

def function(module, name, registers, instructions):
    body = "\n".join(f"{pc}: {op}" for pc, op in enumerate(instructions))
    replacement = f"func {name} {registers}\n{body}\nend"
    result, matches = re.subn(rf"(?ms)^func {name} \d+\n.*?^end$", replacement, module)
    assert matches == 1
    return result

# Keep both staged inputs, both entry loads and the original frame size.
# The parity predicate returns 0/1 from a single remainder on those inputs.
cheap = [
    "testarity 0 2 7", "getelem 1 0 0", "getelem 2 0 1",
    "loadk 3 0", "loadk 4 1", "rem 6 1 2", "return 6", "fail 2",
]
Path("short_call.nvb").write_text(function(source, "prime", 10, cheap))

# X1..X4 retain the outer loop state, X5 holds the next candidate, X6..X8
# stage the original arguments, X9 and X10 hold the two original entry loads.
# X11..X15 give the inner recur exactly five scratch registers to discard.
head = [
    "testarity 0 3 END", "getelem 1 0 0", "getelem 2 0 1", "getelem 3 0 2",
    "loadk 4 0", "testgt 1 2 8", "move 5 3", "jump DONE", "add 5 1 4",
    "loadk 6 3", "move 7 1", "move 8 6", "loadk 9 0", "loadk 10 1",
]
real = [
    "mul 11 8 8", "testgt 11 7 18", "move 12 9", "jump 25",
    "rem 13 7 8", "testeq 13 10 22", "move 14 10", "jump 24",
    "add 8 8 9", "recur 14 10", "move 12 14",
]
tail = ["add 3 3 12", "move 1 5", "recur 5 4", "return 5", "fail 2", "fail 2"]
for name, body in [("full_inline", real), ("short_inline", ["rem 12 7 8"])]:
    ops = head + body + tail
    ops = [op.replace("DONE", str(len(ops)-3)).replace("END", str(len(ops)-1)) for op in ops]
    Path(name + ".nvb").write_text(function(source, "count", 16, ops))
    # smallrun handles jumps and recur internally. A nop yields control back
    # to ordinary dispatch before each candidate's first divisor iteration.
    # Relocate all absolute PCs (including the backedge) across the new nop.
    index = 14
    fenced = []
    target_arg = {"testarity": 3, "testgt": 3, "testeq": 3, "jump": 1, "recur": 1}
    for op in ops:
        parts = op.split()
        dest = target_arg.get(parts[0])
        if dest is not None and int(parts[dest]) >= index:
            parts[dest] = str(int(parts[dest]) + 1)
        fenced.append(" ".join(parts))
    fenced.insert(index, "nop")
    Path(name + "_entry.nvb").write_text(function(source, "count", 16, fenced))

    # Replace the call itself and its return with one ordinary-dispatch nop
    # each. Entry loads and the caller continuation then start in the same
    # interpreter as in stock. Branches to the result land on the return nop.
    start, finish = 12, len(head) + len(body)
    both = []
    for pc, op in enumerate(ops):
        if pc in (start, finish):
            both.append("nop")
        parts = op.split()
        dest = target_arg.get(parts[0])
        if dest is not None:
            target = int(parts[dest])
            parts[dest] = str(target + (target >= start) + (target > finish))
        both.append(" ".join(parts))
    Path(name + "_boundary.nvb").write_text(function(source, "count", 16, both))



# Each arm occupies every position six times and follows every other equally.
arms = ["full_call", "full_inline", "short_call", "short_inline"]
Path("orders").write_text("\n".join(" ".join(p) for p in permutations(arms)) + "\n")
