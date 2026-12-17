# M40 on zombie (9front AMD64)

Short reports improved in 39 of 40 matched pairs. The [ARM64
long-report throughput loss](../README.md) did not reproduce on zombie.
Neither service showed a clear throughput change.

| Workload | M39 warm us | M40 warm us | Paired throughput | 95% interval |
|---|---:|---:|---:|---:|
| Five reports, 12 readings | 708.81 | 660.38 | +7.47% | +7.00 to +7.74% |
| Five reports, 96 readings | 1484.24 | 1489.98 | -0.19% | -0.88 to +0.61% |
| One short report workload | 639.64 | 583.02 | +9.50% | +9.22 to +10.25% |
| Mixed services | 57248.19 | 56409.76 | +0.62% | -0.13 to +1.99% |
| Echo only | 20571.34 | 20628.74 | +0.25% | -0.84 to +0.97% |

The table pools all 40 launches per build. The times are medians.
Throughput uses the median of within-pair ratios, which can give a
different sign for a small change such as echo. The two series gained
7.16% and 7.58% on short reports. Both cold short and cold long
reports were faster in each series. Collection counts, largest
collected heaps and host allocation high-water growth were unchanged.

Pooled runnable peer p99 dropped from 5.15 to 4.40 us for short
reports. Slow M39 launches skew that comparison. The median launch
p99 fell from 4.675 to 4.400 us. Long-report pooled p99 rose from
2.60 to 2.80 us. That increase shrank from 0.35 us in the first
series to 0.05 us in the repeat. The median paired change in
launch p99 was zero. Treat this as a latency result to watch.

## Verification

Zombie built the [same six files](saved/source) with 6c. Both the
ordinary suite and the full suite using the AVL and loop JITs passed,
as did `mk jit-check`. In each child mode the grant test forced 252
moving collections, with zero paired calls and zero selector caches.
The [uninstrumented build](saved/activity) used compiled call frames
even with pairing explicitly requested. No direct calls or child saves
occurred. AMD64 shares the executor changes to small integer tests
and dispatch after a move. This comparison cannot attribute gains
to either change individually.

All answers matched the interpreter. Report reductions matched exactly.
Separate [service runs](saved/waits) accounted for empty receives and
gave 24,879,807 units of work for mixed services and 971,495 for echo.
The maximum observed charge was 1,001 with the existing split comparison
rule. No collection failed.

## Reproduce

The [limb protocol](../README.md#replay) supplies the baseline
8450f9cb, the compiler and the [saved bytecode hashes](saved/inputs).
Use a trusted AMD64 CPU host with /mnt/term and choose a fresh path
on both hosts. From the checkout on limb run

```rc
rc bench/runs/m40-calls/amd64/replay.rc /tmp/nervous-check40 zombie
```

Pass the CPU host address if its name does not resolve. This copies
the isolated build inputs to the CPU host, runs the checks and returns
results to limb under the chosen directory in `saved`. Run
`python3 report.py` here on a host with the repository, or pass the
retrieved saved directory. Remove only the chosen scratch directory
on each host after validation.

Both builds use one scheduler, inline collection and the two JITs.
Child saving is off for timing. Each launch measures 24 workers with
nsec from first root dispatch to completion. Average the last four
and compare paired launches, alternating order. Separate peer runs
use 50 ns buckets. [Summary and individual median intervals](summary)
include the 16-pair series, the 24-pair repeat and the pooled results.
Intervals assume independent pairs and have no multiple-test correction.
