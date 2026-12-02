# Timer service default on arm64 limb

Each scheduler starts a helper when it first needs to park with an actor
deadline. The helper posts to the existing work semaphore. A busy
scheduler keeps using its normal pre-dispatch expiry check. The production
helper state is at the end of NvSched to preserve the offsets of existing
scheduler fields. This placement differs from the earlier prototype.
See [the scheduler protocol](../../../../../../docs/sharding.md).

## Busy arithmetic actors

The pre-change and integrated runtimes used the same probes and fixture
from [busy-schedulers](../busy-schedulers/README.md). Each owner had one
continuously runnable arithmetic actor and one recurring timeout actor.
The default quantum was 1,000 reductions. Each duration had one warm-up
pair and 12 measured pairs, balanced by order. Both arms used about four
cores and all measured windows had zero scheduler parks.

| Duration | Build | M arithmetic iterations/s | Wake p95 (µs late) | Wake p99 (µs late) |
|---|---|---:|---:|---:|
| 2 ms | Before | 37.086 | 24.035 | 30.659 |
| 2 ms | Default | 36.854 | 24.117 | 28.451 |
| 20 ms | Before | 37.083 | 23.799 | 25.799 |
| 20 ms | Default | 36.628 | 24.216 | 26.301 |

The median paired throughput differences were −0.77% and −1.59%.
The 95% whole-pair bootstrap intervals were −1.95% to +1.42% and
−2.78% to +0.21%. The earlier prototype's losses were −1.48% and
−1.95%, both with intervals below zero. The rerun still allows a small
cost. It cannot assign a change to helper state placement. The table
uses medians of each build and pooled wake percentiles. [Paired results](busy-analysis.txt)

## Journaled counter at 450 requests/s

The same four-scheduler pre-change server served both one-scheduler clients.
Two lanes shared a TCP connection on limb, one lane per journal. There
were 480 scheduled operations per trial and 24 measured pairs after warm-up.
The auditor verified all 24,000 requests including warm-up against both
journals. Program SHA-1: 3270d9407e8f61e4dce7a2bf56d85bfd783dc313.

| Metric | Before | Default |
|---|---:|---:|
| End-to-end p50 | 4.836 ms | 2.017 ms |
| End-to-end p95 | 10.915 ms | 3.522 ms |
| End-to-end p99 | 13.145 ms | 4.541 ms |
| Scheduled-to-issued p99 | 10.252 ms | 1.442 ms |
| Median replies/s | 449.26 | 449.90 |

The integrated timer recovered 8.605 ms (65.5%) of end-to-end p99. It won
22 of 24 pairs; the 95% paired interval for the pooled difference was
−9.003 to −1.837 ms. Both arms still saw one issue gap above 20 ms; the
longest was 21.113 ms before and 74.800 ms with the default. These
untraced maxima have no individual causal attribution. [Journal audit and percentiles](counter-analysis.txt)

## Parked actors

Four owners each ran one actor doing 128 successive receive timeouts at
each duration. One warm-up pair was followed by 12 measured pairs.
Each workload and runtime supplied 6,144 measured wakes. Each owner
fired exactly 128 indexed deadlines on every run, with zero steals.
All four deadline streams overlapped. CPU cost includes the helper procs.

| Requested delay | Build | Wake p95 (ms late) | Wake p99 (ms late) | CPU µs/wake |
|---|---|---:|---:|---:|
| 2 ms | Before | 10.472 | 10.617 | 17.21 |
| 2 ms | Default | 0.568 | 0.596 | 18.23 |
| 20 ms | Before | 1.788 | 2.392 | 17.74 |
| 20 ms | Default | 1.709 | 1.993 | 24.06 |

The service improved trial p99 in all 12 pairs at both durations. The
largest recovery was at 2 ms, where per-sleep tick accounting could
charge zero elapsed time. The integrated build saved about 10.02 ms of
pooled p99 lateness there. With 20 ms timeouts the pre-change build
already did much better in this series than in the earlier four-scheduler
capture. The pooled saving here was 0.40 ms. [Per-arm statistics and intervals](idle-analysis.txt)

## Verification and reproduction

From a checkout at the acceptance revision, make separate disposable trees
for the integrated runtime and the preceding runtime. Reverse runtime.diff
in the latter with patch -R -p1 and rebuild each executable against its
own header. The historical prototype patch is unnecessary for this series.

For the busy run, follow [busy-schedulers](../busy-schedulers/README.md)
with its unchanged instrumentation, fixture, build script, trial order
and reporter. Use [four-schedulers](../four-schedulers/README.md) for the
parked run. For the journaled counter use the parent directory's measure.rc,
orders.rc and report.py with the two runtime binaries named base and timer.
The server always uses base. The raw archive's runs directory contains
busy samples, idle/runs contains parked samples, and counter/trials
contains counter samples and journals. The first exploratory busy series
overlapped benchmark setup and was discarded in full before analyzing
the clean 12-pair run. All reported guest benchmark series ran sequentially
before the full regression suites.

Build regressions with mk tests and invoke rc tests/run.rc. Its timercheck
uses the actual helper to test earlier replacement, cancellation, expiry
before park, long-sleep shutdown and PID retirement over 20 lifecycles.
The scheduler test also interrupts a running machine at idle commit with a
60-second deadline and checks for prompt machine return and helper exit.

The full limb aggregate passed in normal, inline-GC stress, and forced
off-process GC stress modes. All three modes used the same integrated binaries and included
the timer lifecycle and machine-interrupt checks. The archive contains
the final logs; the working-tree test sources and mkfile are the
regression entry points. No 9front kernel changes are required.

## Native Erlang on the same Mac

Native arm64 Erlang/OTP 29, ERTS 17.1.1 with JIT, ran separately with
four online schedulers. One Erlang actor was assigned to each scheduler,
running 128 receive-after timeouts at 2 or 20 ms per trial. After one
warm-up, 12 trials supplied 6,144 wakes per duration. Native lateness
uses a monotonic sample immediately before receive and the first sample
in its timeout clause. The guest measures from the actual armed deadline
to timeout acceptance on rescan. These are comparable actor-visible
timings with slightly different probe positions; they do not isolate VM,
OS or timer implementation costs.

| Requested delay | Old Nervous p99 late | Integrated Nervous p99 late | Native OTP p99 late |
|---|---:|---:|---:|
| 2 ms | 10.617 ms | 0.596 ms | 1.103 ms |
| 20 ms | 2.392 ms | 1.993 ms | 1.190 ms |

The 2 ms case recovered roughly 10 ms from the old guest path. In this
series the integrated guest was ahead of native OTP there and behind it
by about 0.80 ms at 20 ms. Native OTP did not run the journaled-counter
fixture. Its p99 above is deadline lateness rather than network latency.

For arithmetic both runtimes spawned one worker and checked its reply
using the project's sum-of-squares-mod-seven loop. One scheduler, one
warm-up, 12 measured blocks, both iteration counts with alternating order.
The integrated guest took 8 ms versus OTP's 1.6435 ms at 700,000 iterations,
and 88 ms versus 16.144 ms at seven million. The larger loop is less
sensitive to the guest's millisecond reporting resolution. These loops
have no actor deadlines. The timing gain on parked workloads does not
explain arithmetic throughput.

On the Mac use erlc on deadline_otp.erl and the existing
bench/runs/integer-dispatch/arithmetic.erl. Run the deadline module with
erl +S 4:4 -noshell -s deadline_otp run -s init stop. For arithmetic,
use erl +S 1:1 -noshell -eval with the contents of arith_eval.txt.
On limb run arith.rc in an empty directory. Native raw timer observations
are in otp.tsv.gz; report-otp.py reads the uncompressed stream from a file.

Zombie amd64 verification is in [zombie/README.md](zombie/README.md). All three suite configurations passed. At four schedulers, the 2 ms deadline p99 lateness fell from 10.036 ms to 0.183 ms. The 20 ms p99 was essentially unchanged.
