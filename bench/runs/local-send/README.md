# Same-scheduler send on limb

Eight independent ten-actor rings ran 5,000 laps each. Each of 240 trials checked 400,000 hops, all 89 processes completed, and 440,096 accepted messages with zero drops. Whole-ring placement also checked zero steals and exactly four remote sends at two schedulers, or six at four, for the final reports to the coordinator. Both builds executed the same saved bytecode.

| Schedulers | Placement | Before → after, ms | Before → after, million hops/s | Speedup | Missed-lock wait before → after, scheduler-ms |
|---:|---|---:|---:|---:|---:|
| 1 | Normal | 164 → 166 | 2.44 → 2.41 | 0.99× | 0 → 0 |
| 1 | Whole rings | 164 → 164 | 2.44 → 2.44 | 1.00× | 0 → 0 |
| 2 | Normal | 437 → 214 | 0.92 → 1.87 | 2.04× | 696 → 239 |
| 2 | Whole rings | 429 → 191 | 0.93 → 2.09 | 2.25× | 675 → 3 |
| 4 | Normal | 470 → 323 | 0.85 → 1.24 | 1.46× | 1,831 → 1,119 |
| 4 | Whole rings | 511 → 196 | 0.78 → 2.04 | 2.61× | 1,871 → 58 |

These are medians of nine measured blocks after one warm-up. Each block shuffled scheduler count, placement and probe setting and paired the two binaries in randomized order. Wall times and throughput use probe-off runs. Wait times use separate runs with a failed-try probe, summed over local and global acquisitions across schedulers within each run before taking the median. They include time to acquire the lock and be scheduled again after a miss. Waits can overlap. Both builds bypass runtime locking in single-scheduler mode.

With pinning, median global acquisitions fell from 440,289 to 191 at two schedulers and from 440,287 to 201 at four. Under ordinary placement four schedulers still took the global lock 200,476 times per run (unprofiled median). In the four-scheduler profiled runs, the changed build recorded a median of 183,266 cross-owner sends. Remote sends retain the all-shard protocol. The fastest unprofiled result is still the single scheduler.

## Reproduction

Use two isolated builds of the same Nervous working tree on limb, one immediately before the local-send change and one including it. In each scratch checkout apply the [ring diagnostic patch](../ring-locks/diagnostic.patch) and build with mk all. Expose the executables as before/nervous and after/nervous under one guest scratch directory. Compile the [original workload](../independent-rings/manyrings.nv) once into rings.nvb there. The existing ring-placement and lock-probe controls are confined to those diagnostic builds.

Run the [collector](measure.py) on the host with the absolute guest scratch path as its argument. VZRUN can override the default bridge executable. The [raw results](trials.tsv) include wall time, successful and missed lock acquisitions, summed wait, steals, remote wake enqueues and cross-owner sends. Round zero is warm-up. Probe-off runs do not count cross-owner sends or lock misses. [Summary calculations](summary.py) group trials by build, scheduler count, placement and probe.

The full limb regression suite passed. The deterministic local-send test exercises a wrong-generation PID and a live timed waiter on the same shard, checks that the send takes no global lock, and verifies deadline removal and the delivered value. The exitstorm tests finished with zero outstanding fragments at 1, 2 and 4 schedulers.
