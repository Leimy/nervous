# Guarded callbacks on zombie

The regular scheduler ran the four families at 96.17 rounds/s
with sum first and 95.01 with map first. Publishing a second
guarded block improved map-first throughput 6.81x. Native coverage
in that order rose from 2.69% to 98.80% of reductions.
Only the private benchmark driver varied scheduler policy.

## Matched warmups

The second block cost 704 more arena bytes with sum first and 640
with map first. Both warmups execute a checked sum and a checked
hash map build before the barrier. Each timed round has the same work, whichever runs first.
The one-variant control sets `nervous_callbackvariants=0` in the same
four-scheduler executable. The regular launcher also published both
callbacks with this setting omitted on both architectures.

| Policy | Blocks per loop | Sum first, rounds/s | Map first, rounds/s | Sum peer p99, us | Map peer p99, us |
|---|---:|---:|---:|---:|---:|
| Regular | one | 89.54 | 13.96 | 0.28 | 0.26 |
| Regular | two | 96.17 | 95.01 | 11.81 | 0.26 |
| Private adaptive + paired | one | 113.09 | 14.77 | 4.34 | 55.10 |
| Private adaptive + paired | two | 127.04 | 126.28 | 5.12 | 7.26 |

With the regular scheduler, map first improved in 8/8 blocks.
The paired speedup ranged from 5.27x to 8.47x with a median of
6.86x. Aggregate throughput changed by +7.4% with sum first.

With the private adaptive policy, map first improved in 8/8 blocks.
The paired speedup ranged from 7.67x to 9.85x with a median of
8.69x. Aggregate throughput changed by +12.3% with sum first.

## Peer latency

The CPU peer yields after a slice. Peer p99 measures its sampled time
until redispatch. An idle local queue can make that interval very
short even when the peer needs many slow slices to finish its work.
The table below uses the regular scheduler. Finish times are medians
from the runs without peer sampling. Queue sampling runs separately.

| Warmup | Blocks per loop | Trials with a sampled local competitor | Median trial p99, us | Median peer finish, ms |
|---|---:|---:|---:|---:|
| sum | 1 | 0/8 | 0.26 | 65.51 |
| sum | 2 | 2/8 | 0.33 | 64.79 |
| map | 1 | 0/8 | 0.24 | 1355.04 |
| map | 2 | 0/8 | 0.25 | 69.15 |

[Peer samples](peer.tsv) include the pooled p99, count of competing
samples and p99 restricted to those samples. A blank means there were
no observations. These percentiles do not measure RPC response time.

Sum-first pooled p99 rose from 0.28 to 11.81 us. Two of the eight
two-block launches had a sampled local competitor. No one-block launch
did. The median of the eight individual p99s was 0.26 vs 0.33 us.

In [32 additional matched pairs](followup.tsv) with the regular scheduler
and sum first, pooled p99 was 0.36 vs 0.31 us. Both medians were 0.27 us.
Only two one-block and one two-block launch saw a sampled competitor.
The additional 64 launches passed the same checks. This result leaves
latency under sustained contention open. The main comparison excludes
these follow-up runs.

## Cold starts

All 384 unprimed launches published both targets. The lowest native
coverage was 98.58%. The regular scheduler published both guarded blocks
with each of the four variations of the second family.

| Second family | Rounds/s at 32 | Rounds/s at 64 | Peer p99, us at 32 | Contended p99, us at 32 |
|---|---:|---:|---:|---:|
| Persistent pairs | 90.55 | 88.76 | 11.08 | 28.71 |
| New pairs per batch | 85.08 | 83.90 | 8.12 | 20.42 |
| Shared server | 59.19 | 55.69 | 7.62 | 21.85 |
| Alternating | 88.23 | 87.40 | 8.13 | 29.07 |

## Checks and method

Zombie ran a clean 6c build, all 598 regression checks and 239 JIT
checks. Limb passed all 255 JIT checks. Both private drivers captured
a forced stall twice and let a slow progressing run finish. No timed
or sampled launch triggered the three-second progress watchdog.

The [workload and rc example](../README.md) apply to both machines.
The saved bytecode matched ARM64 byte for byte. Zombie ran a normal
AMD64 9front kernel, four schedulers and 1,000 reductions per slice.
Eight blocks reversed family start order and rotated the four
scheduler policies. Each rate uses total rounds divided by total
guest elapsed time. Peer percentiles use pooled nearest ranks from
separate launches. No latency samples were taken for 64 rounds. One of the 3,489,247
sampled peer delays exceeded 1 ms, in the private fixed-placement
alternating case.

All 832 main launches passed the send, progress, lock handoff and
publication checks. Native pauses and resumes balanced, and work
matched ARM64 after removing the three reductions per empty receive
retry. Both warmup orders with new pairs used 497,210,950 adjusted
reductions at 32 rounds. [Warmup data](orders.tsv) include code size
and collections. [All series](mixed.tsv) include the other policies.
