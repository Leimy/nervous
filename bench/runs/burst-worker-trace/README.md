# Where burst workers spend their p95 latency

On limb, four schedulers ran eight persistent ten-node rings, 40,000 useful hops per burst, with a 40 ms receive timeout between bursts. The current destination-shard runtime had a send-to-handler p95 of **3.558 ms**, versus **5.411 ms** for the idle-admission prototype. The prototype had the higher p95 in 16 of 20 paired runs. The [previous, lighter trace](../idle-bursts/README.md) measured 3.27 and 5.97 ms on this workload.

## Breakdown of matched deliveries

Sort the workers within each build by end-to-end latency and select the nearest-rank p95 delivery. All intervals below come from that same message. Units are microseconds.

| Stage | Current | Idle admission |
|---|---:|---:|
| Start-send marker to mailbox append | 1.500 | 1.417 |
| Append to runnable enqueue | 0.459 | 0.458 |
| First runnable enqueue to first dispatch | 3,553.777 | 5,369.896 |
| Dispatch to handler marker | 1.875 | 39.208 |
| End to end | 3,557.611 | 5,410.979 |

To check sensitivity to the individual message, average the intervals of the 40 deliveries spanning ranks p94 through p96 in each build. Each row is the mean of the same set of messages within a build.

| Stage, µs | Current | Idle admission |
|---|---:|---:|
| Before append | 1.44 | 1.53 |
| Append to runnable | 0.33 | 0.42 |
| Runnable to dispatch | 3,584.93 | 5,307.72 |
| Dispatch to handler | 4.35 | 94.12 |
| End to end | 3,591.04 | 5,403.79 |

Runnable wait accounts for 99.8% and 98.2% of those respective totals, or 1.723 ms of the 1.813 ms difference. In this band 39/40 current and 40/40 prototype sends crossed scheduler ownership at delivery. In 29/40 current and 24/40 prototype cases the target joined an otherwise empty runnable queue. Only one target in each band changed owners before first dispatch. Queue depth excludes a currently executing actor. The records identify the delay up to dispatch but cannot tell whether the destination scheduler was asleep, waiting for a lock, executing a quantum, or off CPU. Tracing that scheduler's activity is the next way to distinguish them.

## Checks and method

The probe carries the coordinator's burst/worker send marker across its quantum into the actual send. Under destination protection it tags the target process, timestamps the linked mailbox fragment, and records the first runnable enqueue and the number already in the queue. Further enqueue events track changes of owner without resetting the clock. The dispatch timestamp follows the transition to running under the owner shard. A second timestamp precedes interpreter execution. The final timestamp is the first marker in the matching handler. All timestamps use the same guest monotonic clock and are written to in-memory records until join.

There were 1,920 measured workers per build (20 paired blocks × 12 bursts × 8 workers). Block zero and the first burst per invocation warmed up the benchmark. Each run verified 572,312 accepted sends, zero drops, 89 completions, zero faults and the fixture's expected hop counts. All measured recipients were waiting off CPU at append. Every stage chain was present and monotonic. All four schedulers slept through the middle 20 ms of every measured quiet gap.

## Reproduce

Prepare the stock and prototype scratch source copies as in [the burst benchmark](../idle-bursts/README.md), including its markers.py and the original bursts.nv compiled once. Apply [trace.py](trace.py) to each copy after markers.py, then build each with mk nervous on limb. Use the same guest directory layout with stock/nervous, proto/nervous and burst.nvb. On the host run [measure.py](measure.py) with the absolute guest directory as its argument. Run [summary.py](summary.py) in the output directory to summarize [the timestamp records](deliveries.tsv). Raw times are nanoseconds. The TSV includes the warm-ups.
