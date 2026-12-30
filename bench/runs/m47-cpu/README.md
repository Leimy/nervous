# M47. Where four schedulers spend their time on limb

The largest cost was waiting to run **after** a wake. A scheduler
process can still be inside semacquire or rendezvous when it is ready
to run. Timing those calls alone overstates the time waiting for work
or a lock. No scheduler or kernel policy changed in this experiment.

## Time budget

Four schedulers provide four scheduler-seconds per wall second. These
are time-weighted totals from the kernel-traced runs. Each column sums
to about four after rounding.

| State (seconds per wall second) | Folds | Local services |
|---|---:|---:|
| On a virtual CPU, including kernel time | 1.056 | 0.988 |
| Asleep on the idle semaphore before Ready | 0.077 | 0.062 |
| Waiting for the machine gate handoff | 0.215 | 0.478 |
| Waiting for shard handoffs | 0.308 | 0.242 |
| Runnable, measured Ready to Run | 2.181 | 2.132 |
| Additional estimated runnable time for missing Run events | 0.131 | 0.087 |
| Other or unresolved, including start and exit edges | 0.033 | 0.010 |

The lock numbers estimate time waiting for a rendezvous partner. They
include less than 0.00002 seconds per second in reverse handoffs where
the unlocker arrived first. Observed ready time inside lock calls goes
in the runnable row. User and kernel execution, including any spinning,
goes in the CPU row. A scheduler process being runnable does not
guarantee that the actor it could have stolen is still available.

The [time budget](residency.tsv) also provides two overlapping views
that must not be added to this table. Folds spent about 1.97 scheduler
seconds off CPU inside idle waits and 0.92 inside lock rendezvous.
Services spent 1.77 and 1.25. Of the directly paired Ready-to-Run
time, 1.76 and 1.62 seconds respectively fell inside idle waits and
0.39 and 0.51 inside lock handoffs.

## Why the wakes differ

[Complete wake chains](wakes.tsv) use one sleep, ready and run event
inside the same semaphore call. Medians and p99 use nearest rank.

| Job and wake source | Complete chains | Asleep p50 (us) | Ready to Run p50 (us) | Ready to Run p99 (us) |
|---|---:|---:|---:|---:|
| Folds, wake a thief | 2,186 | 16.04 | 4,716 | 9,796 |
| Folds, wake the owner | 312 | 82.46 | 1.42 | 2.71 |
| Services, wake a thief | 2,329 | 23.17 | 4,541 | 9,690 |
| Services, wake the owner | 26,920 | 2.08 | 0.88 | 4.96 |

On complete thief wakes, both median time from entering semrelease
to Ready and median time from Run to semacquire returning were under
1 us. A second view with kernel tracing disabled matched credit
publication to wait return. Thief posts accounted for 1.90 and 1.78
scheduler seconds per second of post-publication delay in those runs.
Owner posts accounted for under 0.007 in either workload.

In the [phase counts](phase.tsv), 74% and 77% of complete thief
dispatches fell in the same 2 ms slice of a repeating 10 ms period
(bins 6 and 7 of the ARM64 counter modulo 10 ms). Only 12% and 9%
of the corresponding Ready events fell there. This is a post hoc
observation. The phase origin is specific to this boot.

On this guest /sys/src/9/arm64/dat.h sets HZ to 100. In
/sys/src/9/port/proc.c, ready queues the process and may set the
current CPU's readied hint. runproc tries that hint and scans the
queues with affinity preferences. ARM64 idlehands in l.s checks nrdy
before WFI. A regular interrupt or scheduling opportunity is a plausible
explanation for the clustering. These observations cannot separate
guest scheduling, interrupt delivery and host vCPU scheduling.
A useful next control is a standalone 9front semaphore pair with
the poster either continuing CPU work or blocking immediately.

## Measurement and checks

Limb had ten virtual CPUs. Each run used four Nervous schedulers,
the ARM64 JIT, stock placement, no polling, a 1,000-reduction quantum
and the same [workloads](../m47-multicore/many.nv). Each wave starts
16 workers. A service worker starts a server as well. Collector offload
was disabled. Each workload had 12 matched blocks, all six probe orders
twice, 100 waves per run including cold and slow waves.

| Detail | Folds waves/s | Folds cores | Services waves/s | Services cores |
|---|---:|---:|---:|---:|
| 0. Guarded control and CPU counters | 209.00 | 1.058 | 185.09 | 0.991 |
| 1. Also record handoff timestamps | 208.09 | 1.061 | 184.65 | 0.991 |
| 2. Also collect kernel events | 209.45 | 1.056 | 182.78 | 0.988 |

All 72 runs passed, including 7,200 answers, sends, adjusted reductions,
JIT attribution, final progress totals and 2,299,440 matched handoffs
with no interruptions. The [watchdog](../m47-qlock/README.md) was on
throughout, with a 3 second threshold for measured runs. Its 500 ms
preflight captured the forced stall at 558 ms and let a 1,928 ms paced
run complete. There were no unplanned stalls. All trials remain in
[the block table](residency-blocks.tsv), including one traced fold
block with 0.53 scheduler seconds per second actually asleep.

[Instrumentation](residency.h) records wall ticks and process CPU
cycles at the boundaries of each scheduler's lifetime. The denominator
is the elapsed time from the first scheduler starting to the last one
finishing. The watchdog, compilation, VM setup and final logging are
excluded. Guest CPU accounting includes user and kernel time. The
host's physical CPU utilization was not measured.

Each lane records the idle acquire, credit publications and both
sides of audited QLock rendezvous. The scheduler's gate and four
shards are covered. The positive action is the waiter, the negative
action the releaser. The libc QLp tag can be reused only after the
two participants have met, so [analysis](analyze.py) pairs repeated
uses by entry order, checking opposite actions on the same lock.
Pre-partner delay is capped by the call's elapsed time minus its kernel
cycle increment. This is approximate at syscall boundaries. The
residual column is the signed discrepancy from treating all call
durations less kernel time as off-CPU, including user probe overhead.
The remainder column reconciles the separate state budget above.

In detail 2 the driver enables /proc/trace only on its four processes.
It drains between waves and at turn boundaries, and joins events to
counter ticks using paired /dev/bintime fields before and after each
run. Peak read was 3,608 events out of 16,384. The trace can still omit
or reorder events. SSleep to SReady measures actual sleep in idle calls.
The rendezvous path in /sys/src/9/port/sysproc.c does not emit SSleep.
Adjacent SReady and SRun timestamps per PID give directly observed
runnable time. Where we saw SSleep and SReady but no SRun inside
the idle call (159 folds, 154 services), the extra estimate uses
SReady to syscall return less kernel cycles. It may include other
delays. No missing pairs are filled into the wake percentiles.
No observed Ready-to-Run time overlapped a pre-partner lock wait.

## Repeat

From the Nervous root on an ARM64 guest with the segflush fix,
run `rc bench/runs/m47-cpu/capture.rc full` or replace full with
smoke for a single block. The guest must allow the exclusive
/proc/trace reader. The procedure fails if another reader has it.
The builds run under a new private directory. A failure leaves the
active tag and watchdog evidence there.

Fetch the printed result directory using vzget-tree.sh and run in a
fresh host output directory.

```sh
python3 -B /path/to/bench/runs/m47-cpu/analyze.py /path/to/residency-results
```

Remove only that guest scratch directory once the results verify.
