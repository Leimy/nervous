# Idle admission under burst traffic on limb

Eight persistent rings of ten nodes each run simultaneously at four schedulers with normal placement. All actors are in one VM. After setup and after every completed burst, the coordinator arms a 40 ms receive timeout. When it expires, it sends one start message to each ring owner. The burst ends when all eight return exactly the expected hop count. Ring creation and shutdown are outside the timed interval.

Each of 20 measured blocks pairs the current destination-shard runtime and the idle-admission prototype for both sizes in randomized order. Each process runs 13 bursts; burst one warms up the VM and is discarded, as is the initial warm-up block. That leaves 240 bursts and 1,920 worker deliveries per cell. Every invocation checked 89 completions, zero faults, zero drops, and the exact send count (23,192 or 572,312).

## Throughput

Rates are median run-level useful hops/s. Active time runs from the first start-message marker to collection of the eighth reply. Cycle time includes the quiet period and timer lateness, from timer arm to the same eighth reply. Paired wins compare each run with its partner in the same block.

| Hops per burst | Active, million/s stock → prototype | Change | Including idle, million/s stock → prototype | Change | Faster active, pairs |
|---:|---:|---:|---:|---:|---:|
| 1,600 | 0.321 → 0.328 | +2.1% | 0.035 → 0.035 | +0.5% | 12/20 |
| 40,000 | 1.051 → 1.321 | +25.7% | 0.508 → 0.563 | +10.8% | 20/20 |

The large burst gained active throughput in all 20 pairs. Short bursts won 12 pairs; a paired-block bootstrap interval for the mean active throughput change spans zero (−3.2% to +19.3%).

## Wake latency

Cells give empirical p50 / p95 / p99. The first column starts at the actual stored deadline and includes the guest timer and coordinator scheduling. Release is stamped immediately before the first start send. Each worker is stamped as the first operation of its matching receive clause. Per-worker latency starts at its own send marker, so it excludes preceding fan-out sends but includes mailbox delivery and scheduling. These are actor-visible endpoints.

| Hops | Build | Deadline to first worker, ms | Release to first worker, µs | Each send to its worker, µs |
|---:|---|---:|---:|---:|
| 1,600 | stock | 0.61 / 1.82 / 2.37 | 32.33 / 43.92 / 55.08 | 37.04 / 1,583.99 / 3,034.82 |
| 1,600 | proto | 0.67 / 1.74 / 2.06 | 31.54 / 43.12 / 62.21 | 38.21 / 2,095.20 / 2,982.90 |
| 40,000 | stock | 0.61 / 1.73 / 2.04 | 16.33 / 21.17 / 23.92 | 21.79 / 3,274.40 / 5,956.89 |
| 40,000 | proto | 0.62 / 1.71 / 2.16 | 16.29 / 22.79 / 26.67 | 119.00 / 5,971.85 / 8,169.09 |

On the large burst the first worker started within about 16 µs of release on either build. Across all eight workers the prototype raised p95 from 3.27 to 5.97 ms. Send and handler markers were on different schedulers for 30% of stock deliveries and 50% of prototype deliveries on that burst size. These markers cannot separate runnable-queue delay from the cost of mailbox delivery or establish why placement differed.

Committed idle semaphore intervals on **all four schedulers** covered the entire middle 20 ms of the programmed gap in 960 of 960 measured bursts. Intervals are measured across the actual timed semaphore acquire.

## Reproduction

Build two scratch copies from the destination-shard tree, applying the [idle-admission prototype](../idle-admission/prototype.patch) to one. Apply [markers.py](markers.py) to each source directory before running `mk nervous` on limb. It turns fixture integer prints into in-memory monotonic timestamps and saves long scheduler sleep intervals, then prints the trace after join. The token-forwarding loop has no markers. Compile [bursts.nv](bursts.nv) once with `./nervous -c bursts.nv >burst.nvb`. Place the resulting executables at stock/nervous and proto/nervous alongside the shared bytecode in a guest scratch directory. From an empty host output directory run [measure.py](measure.py) with that guest directory as its argument. Run [summary.py](summary.py) to summarize the raw [burst](bursts.tsv) and [worker](workers.tsv) timestamps, including paired uncertainty and scheduler-locality splits. Raw timestamps are guest monotonic nanoseconds; burst index zero and block zero are warm-ups.
