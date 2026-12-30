# M47. Shared AMD64 JIT on zombie

With the JIT enabled, four schedulers on zombie sustain 2.98x the
one-scheduler rate for immutable hash map construction and 1.83x for
folds. Local request/reply throughput is essentially flat at 0.97x.
Every scheduler committed native work in every enabled multicore run.

## Throughput

Warm waves per second, same bytecode and fixed work per wave.
Scaling compares four schedulers with one in the same execution mode.
CPU equivalents cover all waves at four schedulers. See
[scaling.tsv](scaling.tsv) for CPU use at each setting.

| Host | Work | JIT | 1 | 2 | 4 | Scaling | CPUs at 4 |
|---|---|---|---:|---:|---:|---:|---:|
| zombie | Fold | off | 6.10 | 9.40 | 16.40 | 2.69x | 3.82 |
| zombie | Fold | on | 102.69 | 129.33 | 187.71 | 1.83x | 3.65 |
| zombie | Hash map | off | 22.03 | 37.68 | 63.93 | 2.90x | 3.80 |
| zombie | Hash map | on | 36.65 | 61.62 | 109.35 | 2.98x | 3.76 |
| zombie | Local services | off | 12.05 | 15.02 | 31.26 | 2.59x | 3.88 |
| zombie | Local services | on | 109.40 | 73.21 | 106.52 | 0.97x | 3.09 |
| limb | Fold | on | 262.75 | 216.05 | 215.02 | 0.82x | 1.09 |
| limb | Hash map | on | 77.43 | 99.75 | 117.52 | 1.52x | 1.54 |
| limb | Local services | on | 273.54 | 192.50 | 180.19 | 0.66x | 0.99 |

Across six matched blocks on zombie, the four-way JIT speedup ranged
from 1.77 to 1.88x for folds, 2.78 to 3.18x for maps and 0.93 to
1.08x for services. Four schedulers beat two in every block for
all three workloads. Two were consistently slower than one for services.

At four schedulers the loop JIT accounted for 99.79%, 97.10% and
98.14% of reductions on zombie, respectively. The busiest scheduler
handled a median 27.36%, 28.91% and 26.20% of reductions. With
2,048 request/reply pairs per service wave, the faster handlers expose
coordination costs. Contended QLock handoffs per service wave averaged
469 interpreted and 2,426 native at four schedulers. The native map
workload recorded only 38. Handoff counts do not measure time in
contention. Measuring wait time by caller on the service workload
would help test this explanation.

## Ready to Run

Four schedulers with the JIT enabled, separate traced runs. Median
and p99 are in microseconds for a scheduler woken to steal work.
The interval starts when the guest kernel marks the waiter ready.

| Job | zombie median / p99 | limb median / p99 |
|---|---:|---:|
| Fold | 0.962 / 1.542 | 5,072 / 9,373 |
| Hash map | 0.876 / 2.958 | 4,714 / 9,741 |
| Local services | 0.926 / 1.650 | 4,413 / 9,748 |

Of 888 complete four-way thief wakes on zombie, none took 1 ms.
On limb, 519 of 643 took at least 1 ms. This rules out frequent
millisecond delays in the observed zombie wakes. It does not identify
an idle instruction or an interrupt as the cause of limb's delays.

[Dispatch data](dispatch.tsv) separate owner, thief and stop wakes.
Only complete Sleep, Ready, Run chains enter percentiles. For the
four-way JIT thief rows we excluded 58 other event sequences and two
waits without events on zombie, and 43 other sequences on limb.
Across all trace runs 27 of 432 user clock markers were missing on
zombie and none on limb. Restricting zombie to workers with both
markers gives four-way thief medians of 0.966, 0.888 and 0.932 us.

## Validation and repeat

- Use the [paired driver](../README.md#repeat) and the current
  [report](../report.py) without `--legacy`. Both hosts compiled from
  the same sources and produced identical saved bytecode. Both ran
  locally with stock placement, inline GC and a 1,000-reduction quantum.
  The opt-in shared path compiles eligible loops and callbacks.
  The single-scheduler configuration retains its own optimizations.
- Each [wave](../../m47-multicore/many.nv) runs 16 folds (1,048,576
  element visits), 16 maps (65,536 total inserts), or 16 client/server
  pairs (128 requests each). Each configuration covers all six
  scheduler orders. Warm rates exclude the first three of 16 waves
  in each block, leaving 78. Traces are separate. The [method](../README.md#measurement-and-validation)
  describes clock sources and accounting.
- The 3,000 ms progress watchdog ran throughout. On each host the
  forced stall produced the expected diagnostics and the paced control
  finished without a capture. All 360 runs and 5,760 waves passed
  without an unexpected capture. Answers, sends, adjusted reductions,
  per-worker native totals and lock handoffs checked out.
- Across the 72 multicore JIT runs on zombie, including trace runs,
  [blocks.tsv](blocks.tsv) records 228,717 collections and 17,677
  changes of scheduler between native batches. Of these, 10,127
  consumed a saved retry after migration. See [M47 acceptance](../../../../milestones/47-multicore-jit.md#amd64-acceptance-on-zombie)
  for the independent GC, migration and fairness tests.
