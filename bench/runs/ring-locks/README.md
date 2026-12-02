# Independent rings under shared scheduler locks

The fixture runs eight ten-actor rings for 5,000 laps each. All 166 shared-runtime trials on limb returned 400,000 hops, completed all 89 processes and sent 440,096 messages without a drop. All variants used the same saved bytecode. Placement is a benchmark-only change in an isolated copy of the runtime.

## Wall times without lock probes

| Schedulers | Normal, ms | Whole rings per scheduler, ms | Striped rings, ms |
|---:|---:|---:|---:|
| 1 | 163 | — | — |
| 2 | 435 | 427 | 396 |
| 4 | 474 | 471 | 388 |

Each number is the median of nine measured blocks after warm-up. Within each block the order was shuffled with a recorded seed. Whole-ring placement assigned owners round-robin, let their nodes inherit ownership, and disabled stealing. The striped control used the same owners and disabled stealing, placing each new node one scheduler away from its next neighbor. Both fixed modes preserved the ordinary send and locking paths.

Relative to one scheduler, whole-ring placement recovered 8 of 272 ms at two schedulers and 3 of 311 ms at four, comparing condition medians. Within-block normal-minus-whole-ring differences had a median of 5 ms in both cases, ranging from -3 to 21 ms at two and -32 to 26 ms at four. The striped control was faster despite sending at least 400,000 messages across schedulers. These policy contrasts include placement and stealing interactions.

## Lock acquisition

| Schedulers | Placement | Cross-owner sends | Slow global acquisition time, scheduler-ms | Slow local acquisition time, scheduler-ms | Slow acquisitions as % of available scheduler-time |
|---:|---|---:|---:|---:|---:|
| 2 | Normal | 163,811 | 705 | 0.25 | 63% |
| 2 | Whole rings | 4 | 665 | 0.37 | 62% |
| 4 | Normal | 177,132 | 1,798 | 0.08 | 77% |
| 4 | Whole rings | 6 | 1,898 | 0.18 | 80% |

The slow-path probe tries each QLock once, then times the blocking acquisition only after the try fails. Global covers acquisition of the runtime gate and all scheduler shards under that gate. Local covers a scheduler acquiring just its own shard. Cross-owner sends count actual sender/recipient ownership under the gate. Whole-ring crossings are the final reports from owners outside scheduler zero. All fixed-placement trials checked for zero steals.

Times are summed across schedulers. Each percentage is the median of a per-run ratio, summed acquisition time divided by scheduler count times wall time. It includes time to acquire the lock and be scheduled again after a miss. Slow-path timing itself raised normal wall times to 557 and 587 ms. Three additional measured blocks used the existing full profiler, timing every acquisition including uncontended ones. Normal wall times then reached 1,492 and 1,535 ms. Gross profiled totals should not be subtracted from unprofiled wall time.

Every ring send enters hostsend, which takes the runtime gate and all shard locks even for a receiver on the same scheduler. The single-scheduler forced-lock control went from 163 to 194 ms, with zero missed acquisitions measured in its separate probed runs.

## Separate runtime control

One, two, or four concurrent single-scheduler Nervous machines, all on limb, divided the same eight rings equally. Locks were explicitly enabled in every machine. Median whole-group times were 207, 111 and 65 ms respectively over nine measured rounds after warm-up. This clock included fork, loading saved bytecode, setup and exit. Independent machines have separate gates, shards, allocators and coordinators. This shows the guest can run the workload in parallel and leaves the exact uninstrumented cost of each shared structure open.

## Evidence and reproduction

[Shared-runtime trials](trials.tsv) use placement 0/1/2 for normal/whole/striped and probe 0/1/2 for off/miss-only/full. Round 0 is warm-up. Miss and cross-send fields are populated only when their probes are enabled. [Representative scheduler reports](raw) include per-scheduler work and both lock domains. [Separate-runtime clock samples](split-times.txt) are in nanoseconds. [Stock binary cross-check](stock-check.txt) pairs the original executable and the diagnostic executable with probes and placement disabled.

Apply [the diagnostic patch](diagnostic.patch) to a scratch copy of Nervous, then build it on limb with `mk all`. The [host collector](collect.py) expects an absolute guest scratch directory with the diagnostic executable at `src/nervous` and the compiled [independent rings fixture](../independent-rings/manyrings.nv) at `rings.nvb`. Run the collector from an empty host directory with that guest path as its argument. Set VZRUN to select the guest bridge. [Report calculations](report.py) read the TSV in the current directory.

For the split control, add `fn isolated(n) { launch(n, self); collect(n, 0) }` to a scratch copy of the fixture and compile it to `split.nvb`. In the guest scratch directory build [split.c](split.c) with `7c -o split.7 split.c && 7l -o split split.7` and run `rc split.rc`. The [control script](split.rc) verifies every child's individual count.
