# Four workers, 32 pending tickets

[Source](../../pool.nv) · [Per-trial results](results.tsv) · [Pool contract](../../../docs/pool.md)

The stock 9front interpreter ran locally on each machine with four
schedulers. In each wave every client submits one request, then the
coordinator waits for all outcomes before the next wave. The job sums
`(i * i) % 7` from 1 through 70,000. Each successful response must be
140,000. These are local calls with no network, retries or persistence.

| Host | Clients | Jobs/s | Busy | Job p99 ms | Busy p99 ms | Allocation KiB |
|---|---:|---:|---:|---:|---:|---:|
| limb ARM64 | 4 | 10,283 | 0 | 0.410 | - | 157 |
| limb ARM64 | 36 | 9,917 | 0 | 3.562 | - | 551 |
| limb ARM64 | 64 | 9,778 | 33.9% | 4.864 | 2.821 | 867 |
| zombie AMD64 | 4 | 4,950 | 0 | 0.957 | - | 161 |
| zombie AMD64 | 36 | 5,217 | 0 | 6.361 | - | 551 |
| zombie AMD64 | 64 | 4,543 | 43.7% | 7.537 | 1.915 | 860 |

At 36 clients all 34,560 requests per machine completed across five
trials. The queue reached 32. The extra waiting increased p99 by a
factor of 8.7 on limb and 6.6 on zombie. More waiting room would buy
little throughput for this CPU workload.

At 64 clients the stock runs returned 40,631 successes and 20,809 busy
replies on limb, 34,591 successes and 26,849 busy replies on zombie.
The four running and 32 pending jobs are a simultaneous limit. Jobs can
finish while other clients in a wave are still submitting, so a wave
can complete more than 36 jobs. A busy response still waits for the
manager to schedule the admission decision.

## Memory and duration

The stock launcher reports the high-water growth of the host allocation
break across the VM run, including clients and messages. It does not
measure resident pages, all preallocated memory or the pool in isolation.
The peak live actor count was 14, 78 and 134 respectively. Each outstanding
call can have a private reply actor in addition to the client. Limiting
queued jobs alone does not bound the number of senders.

The final stock trial at 64 clients increased the request count eightfold,
from 12,288 to 98,304. Limb completed 65,673 jobs and declined 32,631 at
867 KiB. Zombie completed 55,305 and declined 42,999 at 864 KiB. Both
reached 32 pending and 134 live actors. This is a check at fixed concurrency
and payload size. Larger messages or more callers can raise memory usage.

## Reproduce

Build from the same sources in a fresh scratch tree on each host.

```rc
rc bench/pool.rc results
```

The [driver](../../pool.rc) clears inherited collection stress for timing,
compiles the module once and runs five trials with the load order reversed
on even trials. Four clients run 1,000 waves. Other trials run 192 waves
except the final 1,536-wave memory check. Keep the output directory for
raw samples, scheduler stats and validation. [Reducer](../../pool.awk)

- Jobs/s divides successful calls by the stock launcher's measured VM
  wall time, including client and worker setup and shutdown. Each table
  entry gives the median of five trials. Busy percentages use totals.
- A [separate build](../../pool-build.rc) substitutes a [timestamp
  recorder](../../pool-clock.inc) for the print handler in a generated
  copy of the scheduler. The stock scheduler source and binary stay
  unchanged. Each client records a scheduler-clock timestamp just before
  the call and another after checking its result. Each request owns one
  array index. The parent flushes the buffer after the run.
- The measurement runs reuse the same saved image, with markers enabled.
  Their admission mix can differ from stock. The reducer checks every
  index and outcome count and takes the nearest-rank p99 separately for
  successes and busy replies. The table reports the median of the five
  p99 values. The maximum trace size is 32,768 requests.
- Timing is separate from the [deterministic failure tests](../../../tests/service/pool.nv).
  The load tests expect zero faults, worker replacements and timeouts.
