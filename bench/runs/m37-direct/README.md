# M37 | Direct native calls on limb

Calling a separately compiled leaf and returning to the generated caller
halved warm time on `through_fair`. The fast path closed **68%** of the
warm elapsed-time difference with native Mac Erlang. Forest Part One
made zero direct calls. Its paired warm median changed by 0.07 us.

## Matched timings

Median microseconds on one scheduler, two series of 48 measured rounds.
The stock column uses M36 with the timer. Off and on use the same
prototype executable. The comparison of interest is off versus on.

| Job and cache state | M36 | Off | On | On wins | Mac Erlang |
|---|---:|---:|---:|---:|---:|
| Calls, cold | 279.39 | 265.79 | 241.25 | 70/96 | 39.625 |
| Calls, reset | 266.35 | 244.96 | 230.17 | 63/96 | 39.625 |
| Calls, warm | 150.21 | 150.00 | 75.03 | 96/96 | 39.625 |
| Forest, cold | 1002.25 | 981.33 | 938.56 | 52/96 | 394.229 |
| Forest, reset | 975.54 | 979.18 | 971.16 | 49/96 | 394.229 |
| Forest, warm | 676.56 | 673.10 | 669.13 | 48/96 | 394.229 |

The two warm call comparisons were 149.50 to 74.44 us and 150.58 to
75.60 us. Pooled median paired saving was 75.12 us (interquartile range
72.9 to 76.6). Relative to the Mac median, the warm ratio fell from
3.79x to 1.89x. Gap closed is (off - on) / (off - Erlang), using
medians. Cold time fell 9.2%, closing 10.9% of the cold difference.
Cold runs include compiling an extra loop site. The current launcher
discards generated code at shutdown.

Forest's two warm series went in opposite directions. Both cold and warm
runs had identical JIT counters with the switch on and off. Forest's
`scan` reaches its call with a virtual grid match to commit, and
`corners` itself contains grid calls. Both exceed this experiment's
scope. Treat Forest as a negative control. There is no demonstrated
improvement on that program.

A fresh build with the [driver](run.rc) repeated both series. Warm calls
fell from 150.75 to 74.50 us, another 96 of 96 wins and 68.6% of the
gap closed. Cold calls fell from 301.02 to 249.12 us (67 wins).
Warm Forest went from 670.76 to 675.39 us with 46 wins. Both builds
recorded the same counters. Run `python3 report.py confirm` for the
[replay](confirm/limb.tsv) and its [second series](confirm/repeat.tsv).

## What happened

The [scratch patch](direct.patch) recognizes a verified register call to
an already published tagged leaf. It checks the loop header, arity,
frame and register limits, original caller arguments and space for the
constructor path back to the caller's recurrence. It never looks at
function names or the benchmark constants. The child is limited to 32
VM registers, no nested direct call, no heap construction, no subsidiary
frame reservation and no partial checkpoint.

The ARM64 emitter calls the child through BLR with its own scratch
snapshot and a bounded work grant. It saves the caller base and link
register, then restores them on return. Only a completed return can
continue. The caller reloads its retained arguments, uses the returned
term and publishes the new heap cursor and registers at its backedge.
No generated code invokes the collector. A guard failure, short grant
or invalid continuation discards the speculative work and restores
the previous fuel. Ordinary dispatch can then build the real child
frame and observe faults, collect or yield at the exact instruction.

This design can replay an unfinished child. The reduction counter
charges only committed work. The existing quantum is unchanged. Avoid
generalizing to long or effectful callees without bounding replay and
checking scheduler latency.

| Warm call counters | Off | On |
|---|---:|---:|
| Direct call and continuation commits | 0 | 919 |
| Ordinary compiled callee entries | 982 | 63 |
| Compiled batches | 2,019 | 261 |
| Native reductions | 73,376 | 77,052 |
| Total reductions | 78,064 | 78,064 |
| Native heap words | 5,868 | 5,868 |
| Collections | 4 | 4 |
| Dispatches | 84 | 84 |
| Pauses / resumes | 41 / 41 | 41 / 41 |

Cold calls committed 862 of 1,000 directly. The program must receive a
peer reply before a zero-time receive to return 64. Forest returned 327
and used 1,748,415 reductions and ten collections throughout.

## Validation

On limb, the JIT checks passed 221,648 existing grant boundaries.
The full suite passed with the scratch JIT launcher and the direct
switch enabled. Coverage includes a competing actor, offloaded collection,
GC stress, heap limits and two-scheduler fallback.

The [additional oracle](grant.inc) uses the existing interpreter comparison
and first warms the same caller through a register call. It then enters
from a tail call and tests every grant from 1 through 157 with all eight
work remainders. A complete iteration costs 78 reductions. It checks the
direct commit count, PC, all live frames, pending charges and heap cursors,
forces moving GC in both executions at each of 1,256 boundaries, and
compares the resumed answers and reductions. Fallback tests cover a bad
list tail after return, a frame limit of one, arithmetic widening, a bad
second row and a child longer than its 83-reduction grant. None committed a
direct iteration. [Check driver](check.rc) and [extra cases](fallback.inc).

## Reproduce

Use the [fixed ARM64 kernel](../../../tools/jit/README.md) on limb. The
[driver](run.rc) copies M36 sources from the project root to a fresh
scratch directory. The private input SHA1 is
`175c67530eaec99dc01a07505d768d4e6a7bfb01`. Runtime revision
`91bf7678942fe2c90970173d6d109de7cbe17764` produced saved bytecode SHA1s
`72904c304fcee8cef9a01c06b0f4530228c7f177` and
`2c5782d1f13b9c440d8a51ca7253803d3863faa4` for calls and Forest.
The switch `nervous_direct=1` exists only in the patched scratch build.

```rc
mk
d=/tmp/nervous-m37-direct-$pid
rc bench/runs/m37-direct/run.rc $d full
```

Omit `full` for JIT checks, the additional oracle and the benchmarks.
The [timing launcher](timer.patch) and [build](timers.rc) use the ARM64
virtual counter around nvmachinerun, with the same module and fresh
schedulers, actors and heaps for each run. The timer includes Forest input,
construction and search. It excludes launching, bytecode loading and JIT
teardown. Each [round](series.rc) rotates through all three executables or
modes, balancing the six possible orders. After a cold execution, the
launcher drops its code cache on either the second or third execution.
The mean of two warm executions counts as one observation per round.
Each series discards round zero.

For [mac.tsv](mac.tsv) copy [mac.sh](mac.sh),
[frame_ref.erl](../jit-frames/frame_ref.erl) and
[transfer.erl](../arm64-jit-calls/transfer/transfer.erl) to a Mac scratch
directory with the same input as forest.in. Run `sh mac.sh`. This calls
the existing trial functions on native macOS OTP 29 with its JIT, one
scheduler, one warmup and 96 timed trials. The Mac column is a single
loaded-code reference repeated in the table. OS, I/O, VM and timing
boundaries differ across systems. There is no matching Erlang cold start.

Run `python3 report.py` beside [limb.tsv](limb.tsv), [repeat.tsv](repeat.tsv)
and mac.tsv for counter validation and separate and pooled medians.
Nervous rows contain round, job, mode, reset index, run index, frequency,
ticks, reductions, collections, dispatches, sites, native reductions,
native words, pauses, resumes, entries, returns, continuations, later-arm
exits, batches and direct commits. Mac rows contain round, job, answer
and nanoseconds.
