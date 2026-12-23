# How actors share a scheduler

A **reduction** is a unit of work the VM charges to the actor it is
running. A **dispatch** gives one actor a turn. A **quantum** is the
budget for that turn. The Nervous launcher normally allows
**1,000 reductions per dispatch**.

Think of two actors on one scheduler. A is summing a long list. B has
a message to answer. Once A uses its budget, the scheduler saves its
place and puts A at the back of the runnable queue. B can answer before
A finishes the list. A resumes with its registers, call stack and
mailbox intact. It gets a fresh budget. No explicit yield is needed.

If B is waiting for a message, it takes no turns until it wakes. If A
is the only runnable actor, the scheduler may immediately pick A again.
So a dispatch count tells you how many turns ran, even when the same
actor took several in a row. With `-p 4` there are four schedulers, each
with its own queue. An idle scheduler can steal runnable work from
another queue. At most one scheduler runs a given actor at a time.

## Count a real call

From the project root on 9front, trace `fn square(x) { x * x }` from
[callbacks.nv](../examples/callbacks.nv). Use its name as the entry
point so we see just the work of `square`.

```rc
mk nervous
mkdir -p /tmp/nervous
bc=/tmp/nervous/square-$pid.nvb
./nervous -L lib -c examples/callbacks.nv >$bc
./nervous -t $bc square 7
./nervous -s -p 1 -X $bc square 7
rm $bc
```

On limb and zombie, the trace was

```text
0 square:0 testarity
1 square:1 getelem
2 square:2 mul
3 square:3 return
value 49
```

The first number is the cumulative charge **before** each instruction.
The number after the function name is its bytecode position. The VM
checks that the argument tuple has one element, extracts 7, multiplies
and returns. Four instructions, four reductions. Starting at another
entry, such as `main`, also charges the caller's work. A compiler can
use a different call sequence there.

`-t` traces a standalone computation. It cannot run actor operations.
Use `-s -r` for scheduled source or `-s -X` for scheduled saved bytecode.
The second run prints 49 and includes this line on standard error.

```text
stats: dispatches 1, reductions 4 (4 per dispatch), timer wakes 0
```

## What changes the count?

Most bytecode instructions cost one reduction. A source line can compile
to many instructions. A call, a recursive jump or a list callback
shares the caller's remaining budget. A tail call saves stack space
while still spending reductions.

- A combined numeric comparison and branch costs two reductions when
  both steps execute. The trace counter can therefore skip a number.
- Structural work can cost much more. For example, comparing two equal,
  independently built eight-element tuples of integers visits nine pairs
  of terms, including the tuples themselves. Starting with no remainder,
  `testeq` costs one base reduction plus one for eight visits. One visit
  carries forward. Comparing a value with itself can stop immediately.
- A send costs its instruction. The message copy has a separate word
  limit. A final result or exit copy observes the traversal limit, but
  the current executor returns before adding those visits to the total.
- The JIT accounts for the bytecode work it completes. A faster native
  path can take less time for the same number of reductions. The counts
  have meaning within Nervous. They are unsuitable for comparing CPU
  speed or equating work with another VM's reductions.

The VM checks the budget at instruction boundaries. A single large
comparison can finish past the budget. A blocking host write or a
collection also takes real time. **A quantum gives runnable actors
opportunities to make progress, with no fixed latency guarantee.**
Use `-w visits` to cap an individual counted traversal. Receive timeouts
use elapsed time in nanoseconds, independent of the reduction counter.

## See a callback give another actor a turn

```rc
./nervous -s -p 1 -L lib -r tests/process/functions.nv fair
./nervous -s -p 1 -L lib -r tests/process/functions.nv main
./nervous -s -G -p 1 -L lib -r tests/process/functions.nv main
```

In [fair](../tests/process/functions.nv), the **first** callback of a
4,096-element fold signals a peer. The **last** callback checks for the
reply with `after 0`. It cannot wait for the peer to catch up. Both actors
share one scheduler, so `'ok` means the peer ran during the fold. The
test also checks that the sum is 8,390,656.

The other two commands run a smaller callback test. Here are the
[M43 results on zombie](../milestones/43-collections.md#amd64-verification).

| Run | Reductions | Dispatches | Collections |
|---|---:|---:|---:|
| `fair` | 132,689 | 138 | 5 |
| `main` | 1,152 | 3 | 1 |
| `main` with `-G` | 1,152 | 196 | 195 |

Why 196 turns for only 1,152 reductions? `-G` forces collection at
allocation checks. A collection request ends the turn **before** the
pending instruction commits. The actor retries that instruction after
collection and pays for it once. GC time is visible in elapsed time
and GC statistics. It adds no bytecode charge of its own. Waiting in
`receive`, finishing or faulting can also end a turn early.

When reading `-s`, compare elapsed time for speed, reductions for VM work
and dispatches for how that work was divided. The parenthesized number
is integer division across the run. A small average can mean frequent
waits or GC. It does not by itself show that the scheduler is unfair.

[Accounting details](bytecode.md#reduction-accounting) · [Scheduler architecture](architecture.md) · [Command manual](../man/1/nervous)
