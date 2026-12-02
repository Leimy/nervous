# Cross-scheduler actor sends on limb

Eight independent ten-actor rings ran 5,000 laps apiece on the 9front/arm64 guest. The baseline already sends directly to a same-shard actor. The candidate also delivers ordinary remote sends on the destination shard after rechecking ownership and PID generation. Both used the same saved bytecode. Every trial returned 400,000 hops, sent 440,096 messages with zero drops, and completed all 89 processes with zero faults.

Normal placement permits stealing. Whole-ring and striped placement disable stealing. Whole rings keep every data hop local. Striped rings force at least 400,000 remote sends at two and four schedulers. Both fixed policies validate actual crossing counts with the probe enabled.

Each cell gives before → after. Wall time and useful throughput come from runs with probes off. Lock wait is the median **sum** of all missed QLock acquisition times across schedulers in separate probe runs, in scheduler-ms. It includes re-scheduling after a miss and can exceed wall time.

| Placement | Schedulers | Wall ms | Million hops/s | Throughput change | Lock wait, scheduler-ms |
|---|---:|---:|---:|---:|---:|
| Normal | 1 | 165 → 166 | 2.42 → 2.41 | -0.6% | 0.0 → 0.0 |
| Normal | 2 | 213 → 199 | 1.88 → 2.01 | +7.0% | 250.9 → 162.1 |
| Normal | 4 | 308 → 372 | 1.30 → 1.08 | -17.2% | 959.2 → 1397.5 |
| Whole-ring | 1 | 162 → 165 | 2.47 → 2.42 | -1.8% | 0.0 → 0.0 |
| Whole-ring | 2 | 193 → 193 | 2.07 → 2.07 | +0.0% | 2.1 → 2.7 |
| Whole-ring | 4 | 202 → 199 | 1.98 → 2.01 | +1.5% | 54.4 → 55.6 |
| Striped | 2 | 370 → 279 | 1.08 → 1.43 | +32.6% | 424.4 → 8.8 |
| Striped | 4 | 420 → 336 | 0.95 → 1.19 | +25.0% | 1172.2 → 239.8 |

Striped rings got faster in all nine measured pairs at both scheduler counts. Under normal placement, four schedulers got slower in all nine pairs (25–140 ms). In the probe-off runs, median remote runnable enqueues rose from 118,516 to 236,514, while successful steals fell from 3,002 to 368. The probe runs show fewer global sections but more time waiting on both standalone shards and global sections. The next measurement should distinguish idle entry, backlog kicks and other callers of the global gate under normal placement.

The limb regression suite passed. In the two-scheduler timer test a remote sender first addresses a retired PID whose slot now belongs to a timed receiver. Its mailbox stays empty. The valid send then takes zero global sections in sharded mode and the receiver consumes the message once, in both timer-first and send-first order. A separate idle-commit test delivers in the interval before semaphore wait.

## What the locks measured

| Placement | Schedulers | Cross-owner sends | Global sections | Shard wait, ms | Gate and all-shard wait, ms |
|---|---:|---:|---:|---:|---:|
| Normal | 1 | 0 → 0 | 0 → 0 | 0.0 → 0.0 | 0.0 → 0.0 |
| Normal | 2 | 64,848 → 7,925 | 67,765 → 14,552 | 87.4 → 160.6 | 170.2 → 0.9 |
| Normal | 4 | 161,292 → 234,228 | 208,265 → 109,510 | 7.4 → 361.7 | 934.6 → 1037.5 |
| Whole-ring | 1 | 0 → 0 | 0 → 0 | 0.0 → 0.0 | 0.0 → 0.0 |
| Whole-ring | 2 | 4 → 4 | 188 → 190 | 1.4 → 2.5 | 0.1 → 0.2 |
| Whole-ring | 4 | 6 → 6 | 201 → 194 | 25.3 → 31.1 | 27.3 → 26.5 |
| Striped | 2 | 400,084 → 400,084 | 462,750 → 147,779 | 0.9 → 2.0 | 423.6 → 6.6 |
| Striped | 4 | 440,094 → 440,094 | 579,673 → 242,340 | 0.3 → 4.1 | 1171.9 → 235.8 |

Global sections count logical gate acquisitions. Their wait includes acquiring the gate and all shards behind it. Shard wait includes both discovery and destination locks taken separately. Under normal placement the two builds can produce different ownership and idle/steal histories even on identical bytecode.

## Reproduction

Prepare scratch copies named `before` and `after` in a guest directory. Apply the [previous probe](../ring-locks/diagnostic.patch) to the local-send baseline and [this probe](diagnostic.patch) to the destination-shard candidate. Run `mk nervous` in each. Compile the [ring fixture](../independent-rings/manyrings.nv) once into `rings.nvb` in their parent directory. On the host run `python3 measure.py /absolute/guest/directory` from an empty output directory. The [collector](measure.py) shuffles conditions and build order within each of ten blocks. Block zero is warm-up. The [320 individual trials](trials.tsv) include that block.
