# M40 Paired register calls on limb

Five short reports fell from **140.98 to 95.36 us** per warm job.
M40 won all 16 pairs. Thirteen of the 16 M40 launch averages were
under 100 us. The slowest was 125.04 us. The earlier [native Mac
OTP 29 measurement](../m40-panel/README.md) was 46.34 us, giving a
remaining ratio of about 2.06 on different systems.

[Zombie measurements](amd64/README.md) cover the AMD64 fallback with
the same inputs and shared executor changes.

## End-to-end worker timing

Each row uses the same bytecode for M39 (8450f9cb) and M40. Times
are median microseconds with child saving off. Throughput is the
median of within-pair ratios, which can differ from the ratio of
the two medians. The last column repeats the comparison with child
saving enabled.

| Workload | M39 | M40 | Throughput | Child on |
|---|---:|---:|---:|---:|
| Five reports, 12 readings | 140.98 | 95.36 | +48.82% | +47.61% |
| Five reports, 96 readings | 626.94 | 642.69 | -3.26% | -1.89% |
| Single short report workload | 93.37 | 87.89 | +4.43% | +6.60% |
| Mixed services | 20150.3 | 19976.1 | +0.37% | +0.15% |
| Echo only | 10471.8 | 10582.7 | -0.78% | -0.93% |

Cold execution costs more. The first short worker rose from 727
to 1213 us in this series. The absolute cold time varied across
series. In a second 16-pair comparison using **one M40 executable**
with `nervous_pairs=0` and `1`, cold time rose from 619 to 727 us
and warm time fell from 135.35 to 95.01 us. Grouping alone gained
42.70% throughput. Both arms include the JIT executor changes for
small integer tests and fast dispatch from moves.

Long reports lost 3.26% throughput in the build comparison. Toggling
pairing alone changed long throughput by -0.33% and echo by +0.16%,
with both intervals crossing zero. The build losses remain unexplained.
The [uninstrumented run](saved/activity) saw 37 paired starts and
30 later entries into the consumer for short reports. Long reports
had zero paired starts and one later entry. Neither service entered
a pair. The 64 servers process 16,384 requests per job. The mixed
case splits them between search and echo. There is little evidence
of an improvement in service performance.

## Correctness and scheduling

Both ordinary and JIT-enabled suites and `mk jit-check` passed.
[Grant checks](saved/checks) compared each active register and frame
against the traced interpreter and forced 266 moving collections
per child setting. They exercised both partial calls. A separately
scheduled actor also replied before the batch ended.

All timed workers matched reference answers. Non-service reductions
matched exactly. [Separate empty receive counts](saved/waits) leave
24,879,807 reductions for mixed and 971,495 for echo after subtracting
three per wait. The turn stays at 1,000 reductions. The observed
maximum of 1,001 includes the existing split comparison rule.
Pooled runnable peer p99 fell from 1.458 to 1.375 us for short reports
and stayed at 0.667 us for long reports with child saving off.

GC counts stayed at 26 for short reports, nine for long and 932 for
mixed services. No collection failed. Largest collected heaps were
unchanged. The optional 64-slot table costs 3 KiB per active module
on ARM64. Host allocation high-water growth for short jobs rose
by 4,136 bytes. There is no new per-actor storage.

## Replay

Use a fixed kernel on 9front ARM64, git/fs with the M39 revision,
and a new private scratch path. Run from the Nervous root.

```rc
rc bench/runs/m40-calls/replay.rc /tmp/nervous-replay40
```

The script overlays the [six files](saved/source) from the checkout
on the M39 baseline. It uses the M39 compiler for all [inputs](saved/inputs).
Both builds use one scheduler, the loop and AVL JITs and inline GC.
[Eligibility and switches](../../../tools/jit/README.md#paired-register-calls)

The [M39 protocol](../m39-integrated/README.md#method-and-replay)
times the root from first dispatch through completion. Average the
last four of 24 workers and take the median over 16 pairs, alternating
order and reversing it across child settings. Separate peer launches
measure last-four-worker waits at 24 MHz. Intervals in the [summary](summary)
use order statistics for individual median changes. The same-executable
controls use only throughput builds, so their zero peer charge has no
latency interpretation.

From this directory in a host copy of the repository, run
`python3 report.py` for the archived results or supply the path
to the retrieved saved directory. Keep the sibling M39 report script
available. Remove only the chosen scratch directory after verification.
