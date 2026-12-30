# M47. Does Nervous scale on zombie?

This is the interpreter baseline before AMD64 shared publication.
See [the new paired JIT run](shared/README.md) for multicore native
execution. The current driver expects native work on both hosts.
Use `report.py --legacy limb/full zombie/full` only for the older logs.

Yes, for these three interpreted workloads. On physical AMD64, all six
matched blocks exceeded 2x throughput at four schedulers for every job.
They used 3.82 to 3.88 guest CPU equivalents. On limb the service
workload used 1.07 and was essentially flat. Both ran identical
verified bytecode. Neither the runtime nor the kernel was changed.

## Matched interpreter runs

Each cell gives warm waves per second and mean CPUs used over the
scheduler lifetime. Higher throughput is better. Scaling divides
four-scheduler throughput by one-scheduler throughput on that host.

| Host | Workload | 1 | 2 | 4 | Scaling |
|---|---|---:|---:|---:|---:|
| zombie | Fold | 6.13 / 1.00 | 9.54 / 2.00 | 15.83 / 3.83 | 2.58x |
| limb | Fold | 16.64 / 1.00 | 24.30 / 1.52 | 32.75 / 2.24 | 1.97x |
| zombie | Hash map | 21.90 / 1.00 | 36.11 / 1.99 | 60.06 / 3.82 | 2.74x |
| limb | Hash map | 50.00 / 1.00 | 72.33 / 1.42 | 93.29 / 1.86 | 1.87x |
| zombie | Local services | 11.90 / 1.00 | 14.90 / 1.99 | 29.99 / 3.88 | 2.52x |
| limb | Local services | 31.03 / 1.00 | 30.94 / 1.03 | 30.46 / 1.07 | 0.98x |

The median busiest scheduler's share of reductions at four schedulers
was 26.2%, 26.7% and 25.5% on zombie. Four CPUs were doing real work,
although scaling was sublinear. In services, zombie had 468 contended
QLock handoffs per wave versus 1,964 on limb. The absolute service
rates converged even though limb started 2.6x faster. Architecture,
kernel, virtualization and time per turn all differ. These measurements
cannot isolate one cause of the scaling difference.

## Wakeup latency

Idle scheduler woken to steal work, kernel Ready to Run, median / p99
in microseconds. Separate traced interpreter runs. No thief at one
scheduler. Wakes for a scheduler's own work are counted separately
in [dispatch.tsv](dispatch.tsv).

| Job | zombie 2 | limb 2 | zombie 4 | limb 4 |
|---|---:|---:|---:|---:|
| Fold | 0.762 / 1.452 | 2006 / 9847 | 0.872 / 3.526 | 4902 / 9459 |
| Hash map | 0.809 / 1.437 | 3772 / 9790 | 0.928 / 4.393 | 2946 / 9887 |
| Local services | 0.980 / 1.524 | 4186 / 9795 | 0.990 / 1.519 | 3693 / 9982 |

At four schedulers, zero of 873 complete thief dispatches took at
least 1 ms on zombie. On limb, 663 of 841 did. The median for waking
the owner on limb was only 1.0 to 2.0 us. This distinction matters
when comparing with the [standalone semaphore tests](../m47-semwake/README.md)
and [placement controls](../m47-semwake-cpu/README.md).

The normal idle wait uses blocking semacquire. The pre-sleep
nonblocking check drains any outstanding credits. The measured wait
begins after the kernel marks a sleeping scheduler ready. The earlier
tsemacquire timeout issue is separate. The present data are consistent
with slow pickup of work on idle CPUs on limb. They do not tell us
which interrupt occurred or how much time the hypervisor contributed.

## JIT switches

The [M47 shared compiler](../../../milestones/47-multicore-jit.md)
supported only 9front ARM64 at this checkpoint. In lib/jitamd64.c, nvjitpin returned
nil. On zombie we observed native reductions at one scheduler and
zero at two and four with the switches requested. The latter are
fallback checks. Comparing them to a one-scheduler JIT baseline would
mix execution modes. The matched table above disables both JITs.

| JIT requested | Fold waves/s | Map waves/s | Service waves/s |
|---|---:|---:|---:|
| zombie 1 | 104.03 | 35.15 | 110.66 |
| zombie 2 (fallback) | 9.98 | 36.37 | 15.07 |
| zombie 4 (fallback) | 16.02 | 62.12 | 31.14 |
| limb 1 | 263.77 | 77.47 | 274.00 |
| limb 2 | 220.05 | 98.30 | 200.73 |
| limb 4 | 215.54 | 113.74 | 181.58 |

On limb, the JIT shortens a fold or service wave on one scheduler
to about 4 ms. An idle peer can spend that long just waiting to run.
On zombie in interpreter mode each wave gives the other schedulers
much longer to help. The [follow-up](shared/README.md) measures multicore native speedup on AMD64.

## Measurement and validation

- [M47 fixed work](../m47-multicore/many.nv), 16 workers per wave,
  1,000-reduction quantum, inline GC, stock placement and stealing.
  On both hosts, six blocks cover all scheduler orders. JIT and
  tracing order alternate. Each setting runs 16 waves per block.
  Throughput divides 78 warm waves by their total measured time,
  dropping three per block. See [scaling.tsv](scaling.tsv) for the
  all-wave rate and median-of-block-medians time as additional checks.
- CPU equivalents divide summed scheduler Tos process cycle deltas
  by the common elapsed cycle interval, including kernel time, all
  waves and scheduler edges. They exclude the progress monitor, build,
  VM startup and host CPU use. Tracing is off for all throughput and
  CPU results. The ownership audit and progress monitor stay enabled.
- Each build passed the [watchdog](../m47-qlock/README.md) preflight
  with the intentional 500 ms stall and a paced run over two seconds.
  In 324 runs and 5,184 waves there were no unexpected watchdog trips
  at 3,000 ms. All answers, send counts, adjusted reductions, monitor
  totals, JIT modes and 907,236 lock handoffs checked out. See
  [blocks.tsv](blocks.tsv). The 3,000 ms limit detects lack of overall
  progress. A single delayed peer need not trip it.
- [probe.h](probe.h) records the reason for each credit in destination
  order, serialized by the shard or gate, and brackets each idle wait.
  No external devices, actor timers, GC helpers or interruptions in
  these workloads. An extra shutdown credit may remain unused. For
  latencies we take only one complete Sleep, Ready, Run chain inside
  the call, using differences between kernel timestamps. Percentiles
  use nearest rank. The peak drain was 6,878 of 16,384 events.
- The watchdog uses fastticks on both hosts. Trace windows use uptime
  on limb and nsec on zombie (24-byte bintime). Of 216 expected user
  clock markers on zombie, 15 were absent. All observed markers fit
  their brackets. Requiring both markers on a lane still gives four-way
  thief medians of 0.884, 0.933 and 0.986 us. See the marked columns.
  Missing, ambiguous or event-free waits never enter the percentiles.

## Repeat

On the host, collect these bench/runs directories from the same limb
tree with vzget-tree.sh, preserving the paths under a fresh directory
named tree. Use m47-zombie, m47-qlock, m47-cpu and m47-spin. Then run
from the directory containing tree.

```sh
python3 -B tree/bench/runs/m47-zombie/package.py tree
```

Transfer harness.tar.gz with vzput.sh to a fresh path under
/tmp/nervous on limb. The packaging step derives the private diagnostic
hooks from the existing drivers. From the Nervous root on limb run

```rc
rc bench/runs/m47-zombie/capture.rc full 192.168.1.6 /tmp/nervous/my-run/harness.tar.gz
```

Use smoke for one four-wave block. Both machines need exclusive use
of /proc/trace, working Acid and the 9front C tools. The wrapper uses
authenticated rcpu to zombie and runs on the peer and locally in turn.
The recorded full runs were launched separately and overlapped on
the two physical hosts. Each host builds locally from the same archive.
No network transfer is inside a measured wave. The result directory
is printed on limb. A failure leaves the active tag and diagnostic
files on the affected host.

Fetch the result subdirectory with vzget-tree.sh and unpack into
separate directories on the host. From the directory containing tree
and the two archives run

```sh
mkdir limb zombie
tar xzf limb.tgz -C limb
tar xzf zombie.tgz -C zombie
python3 -B tree/bench/runs/m47-zombie/report.py limb/full zombie/full
```

After verification remove only the printed limb scratch directory
and the staged input archive. A successful peer copy is compared
before removing its private remote directory.
