# Four schedulers waiting for actor deadlines on limb

Across 12 paired trials per duration, the service improved wake p99 in
every pair. All 24,576 measured timeouts fired from the indexed deadline
heaps, with 128 fires per scheduler per trial. There were four live timer
helpers in the service runs and no runtime steals in either arm.

| Requested delay | Runtime | Wake p95 (ms late) | Wake p99 (ms late) | CPU µs/wake including helpers | Aggregate wakes/s |
|---|---|---:|---:|---:|---:|
| 2 ms | Current | 12.010 | 12.602 | 16.56 | 401 |
| 2 ms | Service | 1.062 | 1.084 | 18.82 | 1,380 |
| 20 ms | Current | 3.305 | 13.522 | 14.76 | 187 |
| 20 ms | Service | 2.975 | 3.814 | 19.57 | 190 |

The service costs about 14% more CPU per expiry at 2 ms and 33% more
at 20 ms. Scheduler CPU alone fell in both cases, but helper CPU exceeded
that saving. At 2 ms, median CPU utilization was 0.66% versus 2.59% of
one guest core; waking sooner also allowed much faster rearming. At 20 ms
the rates were close and utilization was 0.28% versus 0.37% of one core.
Together with the parent journaled-counter test this supports using the
service by default for actor deadlines on limb. CPU-saturated mixed loads
and other architectures are outside these measurements.

## Workload and accounting

The benchmark compares the current scheduler (direct collector wake) and
the timer-service prototype on the same arm64 VM. It preplaces one
Nervous actor on each scheduler with nvprocsteal before starting the
machine. Every actor runs the same receive-after loop for 128 iterations.
Only an expiry can satisfy the receive. The actors rearm after resuming,
so this is fixed work with a closed loop, and the faster arm can complete
more deadlines per second. There is no network traffic or off-process GC.

The two workloads request 2 ms and 20 ms. Each has one warm-up pair and
12 measured pairs. Order is counterbalanced within each workload, with
the two durations interleaved. Every trial records the real absolute
deadline and the existing clock sample at which the scheduler accepts
the timeout branch. Wake lateness is the difference in milliseconds. It
includes time waiting runnable and redispatch. No per-wake logging or
clock syscalls were added inside the timed path; samples are stored in
per-owner arrays and printed after the run.

The kernel publishes user-plus-kernel scheduled process cycles in
_tos->pcycles at syscall return. An alarm(0) immediately before each
endpoint refreshes the reading. Each scheduler measures entry to exit
of schedproc, and each helper measures entry to final retirement credit
in timerproc. Convert each process delta using its own _tos->cyclefreq
and sum across processes. CPU/wake divides by 512 completed deadlines;
CPU cores divides total CPU time by machine run wall time. The CPU
figures exclude setup before schedproc, final process exit, post-run
printing, and CPU that the kernel charges outside these processes.

The auditor checks four nonempty owner streams, exact counts, time order,
helper counts and positive CPU deltas, and verifies that the four actors'
armed-to-resumed intervals overlapped. The C driver rejects any runtime
steal. The measured runs include initial lazy helper startup inside the
scheduler run. Percentiles pool measured wakes per workload. CPU metrics
are medians across trials. Paired differences use the median of 12
within-pair differences; intervals resample whole pairs.

## Reproduce

For this historical comparison from the integrated source, first revert [../default/runtime.diff](../default/runtime.diff) in a disposable copy with `patch -R -p1`. Use that tree as the pre-service baseline before applying the prototype patch. [Integrated default results](../default/README.md)

Use two disposable source trees containing the current guest lib and
include directories. In one, apply the parent directory's timer.patch
with patch -p1. In both trees run instrument.py with lib/sched.c as its
argument and put bench.c at the top level. On limb run rc build.rc in
each tree. Name the trees base and timer, create an empty runs directory
beside them, and run rc series.rc from their parent directory.
Run python3 report.py runs on the host. The archived raw output can be
unpacked and passed to the same report.
