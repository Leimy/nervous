# M47. Two-process semaphore wakeups

The millisecond delay [seen in the Nervous scheduler](../m47-cpu/README.md)
reproduces in a standalone 9front C program on limb. It depends on what
the releaser does next. On zombie all three medians were under 1 us.
No Nervous library, actor scheduler, JIT or application lock is involved.

## Kernel dispatch delay

Time in microseconds from SReady to SRun, using nearest-rank percentiles
over complete waiter traces. The last column measures the entire wake
from immediately before semrelease to immediately after semacquire
in separate runs without /proc/trace.

| Host | Releaser | Valid | p50 | p95 | p99 | >=1 ms | Untraced wake p50 |
|---|---|---:|---:|---:|---:|---:|---:|
| limb | Compute | 768 | 3800.532 | 9113.227 | 9737.142 | 641 | 3919.741 |
| limb | Yield once | 768 | 0.250 | 0.583 | 1.709 | 0 | 0.833 |
| limb | Block | 768 | 0.209 | 0.292 | 0.416 | 0 | 0.542 |
| zombie | Compute | 767 | 0.452 | 0.948 | 1.413 | 0 | 2.226 |
| zombie | Yield once | 768 | 0.499 | 1.081 | 1.628 | 0 | 2.326 |
| zombie | Block | 768 | 0.482 | 0.949 | 1.141 | 0 | 3.121 |

On limb the median compute case took 0.167 us to mark the waiter
ready. The next 3.80 ms elapsed before dispatch. The 12 block medians
ranged from 1.83 to 5.06 ms, bracketing the earlier 4.72 ms fold
result. The 99th percentiles were 9.74 ms here and 9.80 ms in folds.
The untraced median of 3.92 ms confirms the scale without kernel
tracing. In both compute and yield all traced waiter returns occurred
before the releaser finished its compute period on both machines.

On limb, 632 of 768 compute dispatches fell in the two adjacent
1 ms bins straddling a 10 ms boundary, compared with 150 Ready events
there. This post hoc [phase check](semwake-phase.tsv) is consistent
with periodic scheduling opportunities. It does not identify the
source of the periodicity. Zombie is a physical 16-CPU AMD64 server
running a different 9front kernel. Limb is a 10-vCPU ARM64 guest.
CPU architecture, kernel and virtualization all differ. This experiment
does not establish a kernel defect or assign the difference to the VM.

Yielding helps this particular waiter on limb. The actor experiment
also found startup penalties for other actors when yielding. Keep the
runtime policy decision separate from this measurement.

## Protocol

[semwake.c](semwake.c) forks one waiter sharing memory with its parent.
The waiter signals readiness and blocks on a zero-count semaphore.
The parent varies its pre-release compute interval with the same
deterministic seed sequence across treatments. After semrelease it
does one of three things.

* Compute with no system calls for a nominal 15 ms, then wait for
  acknowledgement.
* Call sleep(0) once, compute for the same budget, then wait for
  acknowledgement.
* Immediately block on the acknowledgement semaphore.

Each acknowledgement also arms the next round. Both semaphores must
finish at zero. CPU selection and priorities are left to 9front.
The 30 second alarms bound a stuck test process. They do not pace the
test. Computation uses cycles and the local Tos frequency. The median
observed period after release in compute was 15.00 ms on limb and
14.47 ms on zombie, both longer than the dispatch tail.

[run.rc](run.rc) builds with 7c or 6c. The full run uses every ordering
of the three behaviors twice. Each block runs 64 rounds per behavior
both with and without tracing, alternating which comes first. Only the
waiter is traced. Logs stay on the machine doing the work until after
the run. The 12 blocks give 768 traced and 768 plain observations per
behavior per host, 9,216 total.

User timestamps use uptime on limb and nsec on zombie. Zombie's live
kernel exposes the older 24-byte /dev/bintime format. Two bracketed
kernel event markers per traced run verify that the selected clock
agrees with that kernel's trace timestamps. Only an unambiguous Sleep,
Ready, Run sequence with sleep preceding the release qualifies for the
dispatch percentiles. One zombie compute sample lacked Ready (block 10,
zero-based sample 44). Its 1.871 us overall wake stays in the end-to-end
results. See the [summary](semwake.tsv) and [blocks](semwake-blocks.tsv).
Timing fields are in microseconds. The raw program prints nanoseconds.

## Repeat

From the Nervous root on limb, run the [wrapper](capture.rc) with an
optional authenticated rcpu host. Use smoke for one 16-round block.

```rc
rc bench/runs/m47-semwake/capture.rc full 192.168.1.6
```

The wrapper builds and runs on the peer first, checks the copied
archive before removing its private peer directory, then runs locally.
It prints a fresh directory under /tmp/nervous. Fetch that directory
with vzget-tree.sh. From an empty host directory with the fetched
results at $r, run

```sh
python3 -B /path/to/bench/runs/m47-semwake/report.py "$r/local" "$r/peer"
```

Omit the peer directory for a local-only run. After verification remove
only the printed scratch directory. A failure leaves its logs in place.

For a single-machine test outside the tree put semwake.c and run.rc
in an empty directory and run `rc run.rc full` there. Full and smoke
need exclusive access to /proc/trace. To run without kernel tracing,
compile just semwake.c, for example on arm64, and select plain.

```rc
7c -FTVw -o semwake.7 semwake.c
7l -o semwake semwake.7
./semwake compute 64 1 plain
```
