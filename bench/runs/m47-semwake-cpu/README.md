# M47. Which CPU runs the semaphore waiter?

On limb the waiter was ready in 0.167 us, then waited a median 4.18 ms
to run. In **512 out of 512** ordinary compute trials it ran on a
different virtual CPU from the releaser, before the releaser finished
its work. Forcing separate CPUs still cost 5.07 ms. The observations
point to the time until an idle CPU checks the run queue again.

## Placement controls

Ready to Run from the guest kernel trace, 512 complete chains per row.
Each releaser does 15 ms of work after the release and optional yield.
The last column counts dispatches on a CPU other than the releaser's.

| Placement | Releaser or control | Median | p99 | Other CPU |
|---|---|---:|---:|---:|
| Free | Compute | 4.180 ms | 9.803 ms | 512 |
| Free | Yield once | 0.250 us | 2.084 us | 0 |
| Same CPU | Compute | 15.002 ms | 15.412 ms | 0 |
| Same CPU | Yield once | 0.250 us | 3.083 us | 0 |
| Separate CPUs | Compute | 5.066 ms | 12.793 ms | 512 |
| Separate CPUs | Yield once | 4.883 ms | 12.508 ms | 512 |
| Separate CPUs | Helper on destination blocks after 250 us | 251 us | 254 us | 512 |
| Free | Releaser samples interrupt counts | 3.850 ms | 9.928 ms | 511 |

In the free compute row we caught the waiter in Ready state on
511 trials. All 511 retained the CPU affinity from before the sleep.
Just eight pointed to the releaser's CPU. Only 104 of 512 dispatches
actually went back to the waiter's previous CPU. The other 408 migrated.
The one missed affinity observation still had a complete dispatch trace.

## Was there idle capacity?

Yes, at the guest scheduler level. In 469 of 512 free compute trials,
including 390 of the 418 waits of at least 1 ms, the landing CPU had
**zero** context switches and **one** interrupt between the snapshot
just before the post and the snapshot just after the waiter returned.
All 512 separate-CPU compute trials had that signature. In port/proc.c,
procswitch increments the counter when a process switches out. Another
process running there during the delay would need to switch out to let
this waiter run. This is stronger evidence than an averaged idle percent.
It cannot say whether a host thread was scheduled or how long the CPU
was physically in a low-power state.

Two checks help narrow down when dispatch becomes possible.

* In free-watch, the releaser reads /dev/sysstat repeatedly with 75 us
  of computation between probes. Take only remote waits of at least
  1 ms with zero destination context switches (402 trials). In all 402
  the destination's interrupt counter was still unchanged at a sample
  starting within 90 us of Run (median gap 44.7 us). One interrupt had
  been counted by the waiter's snapshot. About 99.17% of aggregate
  Ready-to-Run time in this subset preceded the last unchanged reading
  (rounded to two decimal places). Sampling brackets the change and
  cannot identify the interrupt source or its exact order relative to Run.
* In split-hot a helper wired to the destination is already awake when
  the post occurs. It watches a shared flag, computes for 250 us and
  blocks. It never wakes the waiter. In 511 trials the waiter ran after
  the helper's pre-block timestamp, once before. Median signed difference
  across all 512 was 0.541 us. The destination can dispatch promptly
  when it has a reason to schedule. This control costs a busy CPU.

## Interpretation

The 9front source on limb provides a plausible mechanism.

* /sys/src/9/port/sysproc.c routes semrelease through semwakeup and
  wakeup. In /sys/src/9/port/proc.c, ready places the waiter on a shared
  priority queue and may set the local m->readied hint. The hint can
  help the releasing CPU pick up that waiter when it schedules. It
  does not reserve the waiter for that CPU. runproc can scan past the
  initial affinity preference on subsequent passes for an unwired process.
* In /usr/dave/work/vz64/l.s, idlehands checks nrdy before executing
  WFI (wait for interrupt). A CPU already waiting there needs a reason
  to resume. The ordinary ready path inspected here has no explicit
  remote interrupt. The vz64 port uses HZ=100, a 10 ms clock period.
  418 of the 512 free compute dispatches clustered in bins 6 and 7
  of uptime modulo 10 ms. The previous fold trace also showed strong
  phase clustering. The origin depends on clock and boot.

Waiting for the next scheduling opportunity on a roughly 10 ms cycle
can account for a typical wait near 5 ms and the 9.8 ms tail of the
[Nervous thief wakes](../m47-cpu/README.md). This is a standalone
reproduction. It cannot identify every interrupt, prove a kernel bug,
or apportion the delay between the guest and the hypervisor. Some
wired waits exceeded a period. A local sleep(0) works here when the
waiter is allowed to run locally. It leaves the remote delay intact
when pinned apart. See also the earlier actor tradeoff
and [two-host semaphore comparison](../m47-semwake/README.md).

## Reproduce

Run from the Nervous root on limb, with exclusive access to /proc/trace,
ten guest CPUs and matching /sys/src/9/vz64 headers. Use smoke for eight
samples of each treatment. Neither the kernel nor Nervous is rebuilt.

```rc
rc bench/runs/m47-semwake-cpu/capture.rc full
```

The wrapper builds with 7c and 7l in a new /tmp/nervous directory.
It prints that path and the active tag. It removes successful builds,
leaving the logs. Fetch the printed directory with vzget-tree.sh.
In an empty host result directory run the following and remove just
the printed guest directory after checking the output.

```sh
python3 -B /path/to/bench/runs/m47-semwake-cpu/report.py /path/to/capture
```

The [summary](placement.tsv) and [block table](placement-blocks.tsv)
use microseconds and nearest-rank percentiles. The script also emits
samples.tsv with individual observations. The free-ge1ms row is a
subset of free. Columns remote_no_cs and remote_no_cs_one_irq filter
remote dispatches by destination context switches and interrupts.
spare50 is a secondary indicator counting additional CPUs with at least
95% recent idle time and no switches or syscalls across the snapshots.

Eight matched blocks rotate eight conditions through every position,
vary the wired pair and share 64 jittered pre-post delays per block.
Only test processes are wired. A sleep after wiring forces a scheduling
pass. No priority changes. Each process has a 30 second alarm.

The kernel trace carries PIDs and timestamps but no CPU number.
[placement.c](placement.c) reads affinity while each process is running
before the post and after the wait, and samples the parked waiter's
affinity between two Ready state reads. [layout.c](layout.c) derives
field offsets from the kernel headers. The test checks structure length,
PID, state, wiring and CPU range. Two user events check clock alignment.
The analyzer requires one Sleep, Ready, Run chain with sleep before
the post and no observed poster switch between the CPU read and Ready.
All 4,096 chains passed. CPU observations are adjacent to trace events,
not atomic with them. The two /dev/sysstat reads bracket a slightly
wider interval than Ready to Run. Only free-watch polls during work.
