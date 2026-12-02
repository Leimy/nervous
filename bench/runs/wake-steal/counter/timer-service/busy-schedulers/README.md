# Actor deadlines with all four schedulers CPU-bound

The current build and timer-service build each ran 12 measured pairs per
deadline duration on arm64 limb. Each scheduler ran a compute actor and a
recurring deadline actor. Throughput is the combined rate of arithmetic
loop iterations. Wakeups are reported in microseconds past the deadline.

| Deadline | Build | Wake p95 (µs late) | Wake p99 (µs late) | Million iterations/s |
|---|---|---:|---:|---:|
| 2 ms | Current | 22.409 | 24.033 | 39.254 |
| 2 ms | Timer | 22.991 | 24.533 | 38.330 |
| 20 ms | Current | 22.540 | 24.083 | 39.187 |
| 20 ms | Timer | 22.999 | 24.915 | 38.259 |

The median within-pair throughput changes were −1.48% at 2 ms and
−1.95% at 20 ms. These changes compare paired runs; the table gives each
build's independent median. The bootstrap intervals were −2.26% to
−0.90% and −2.82% to −0.91%. Both builds consumed about four guest
cores. All four timer helpers had already started. Every measured window
had zero scheduler parks, so deadline delivery was driven by the normal
check before dispatch. The separate executable comparison includes any
effects of compiled code and runtime layout as well as the service.

## Same-executable control

A second 12-pair series per duration enables or disables the service in
one executable. Disabled restores the timed idle semaphore. The switch is
in idle handling, outside the busy dispatch loop. All four helpers were
created when enabled and none when disabled. Both arms again recorded
zero measured parks. The control binary SHA-1 was
06362c6fd0c14f9460e9cc9ddba0ec883f57c333.

At 2 ms the paired throughput change was −0.38% (95% interval −0.90%
to +0.09%). At 20 ms it was +0.08% (−0.13% to +0.40%). The paired
wakeup p99 differences spanned zero at both durations. Enabling the
helpers in this binary did not reproduce the full throughput loss of the
two-build comparison. This experiment does not identify its cause.

The service remains a reasonable default for limb given the earlier
journaled-counter and four-idle-scheduler latency improvements. Track the
small separate-build arithmetic throughput difference when integrating.
This result applies to four continuously runnable compute actors on a
ten-CPU guest, with the production scheduling quantum.

## Workload

On arm64 limb, four schedulers each own one recurring receive-after actor
and one arithmetic actor. Before starting the machine, the fixture places
each actor on its own shard and drives it to its first timed receive.
After an initial 80 ms receive timeout the arithmetic actor stays
runnable, repeatedly doing batches of 1,024 tail-recursive arithmetic
iterations. One host self operation counts each completed batch. This
counts actor work without a message, I/O operation or per-iteration clock
read. The timer actor rearms its 2 ms or 20 ms receive after each expiry.
The VM runs its CLI quantum of 1,000 reductions. No off-process GC is
configured. The guest exposes ten CPUs; the experiment saturates four
Nervous schedulers, not the entire guest.

The 300 ms warm-up gives all four timer services a chance to start before
the arithmetic load. Each owner snapshots its local counters at the first
timeout rescan after warm-up, ending at the first rescan after the nominal
1.5 s measurement window. The reporter checks that the four windows
overlap for over 1.4 s. Lateness is the existing clock sample at timeout
acceptance minus the actor's absolute deadline. Arithmetic throughput
sums completed batches times 1,024 divided by each owner's actual window.
The measurement includes the normal deadline checks, scheduler work and
the same probes in both binaries. There is at most one batch of boundary
rounding per owner. Input loops run continuously until all four owners
finish sampling. No samples are printed during the window.

The driver checks for zero steals and zero scheduler parks in each window.
Before the window it requires that every owner parked, and the report
checks one helper startup per prototype owner. An alarm(0) syscall
refreshes the guest user-plus-kernel process-cycle accounting at each
boundary. The sum of scheduler CPU time divided by the respective window
lengths checks that all four schedulers actually ran. This is a utilization
check for scheduler procs, not a machine-wide CPU measurement.

Each duration has a warm-up pair and 12 measured pairs, with six in each
order. The two durations are interleaved. Reported p95 and p99 pool
measured wake samples. Throughput is the median trial value. Uncertainty
on throughput changes and trial-level latency differences is a
percentile bootstrap of within-pair changes, resampling whole pairs.

## Reproduce

For this historical comparison from the integrated source, first revert [../default/runtime.diff](../default/runtime.diff) in a disposable copy with `patch -R -p1`. Use that tree as the pre-service baseline before applying the prototype patch. [Integrated default results](../default/README.md)

Start with two scratch copies of the current lib and include trees.
Apply the parent directory's timer.patch to the candidate. In each tree,
copy probe.h into lib, run instrument.py on lib/sched.c, put bench.c at
the top level and run rc build.rc there on limb. Name the two trees base
and timer. From their parent, with an empty runs directory, run rc series.rc.
Run python3 report.py runs on the host. Alternatively extract samples.tgz
and pass its runs directory to report.py. The measured executable SHA-1s
were a565f992d0ec3ec01c1ab37107d03c6c9baaa777 (current) and
025dcf9754c40bf231a600887fcea7d2ffacf542 (timer service).

For the control, run switch.py on the instrumented timer tree including
bench.c, rebuild with build.rc, rename run to switch, create an empty
control directory beside the trees and run rc control.rc. Analyze the
control directory with the same report.py. Both sets of raw samples are
included in samples.tgz.
