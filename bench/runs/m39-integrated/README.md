# M39 integrated native path selection

The short report workload on limb now takes about half its previous
warm time. Long reports lost 1.6% throughput. The 64-actor service
gained 23% at the default child setting and 34% with child saving.
The same code on zombie uses compiled frames. See [selector rules and
controls](../../../tools/jit/README.md#adaptive-path-selection).

## What changed

The reference is 694d3f19, already using byte-based admission.
The candidate overlays the four runtime and four test files recorded
in [source](saved/limb/source). Both opt-in JITs run on one scheduler
with inline collection and an unchanged 1,000-reduction turn. Limb
uses 7c on ARM64. Zombie uses 6c on AMD64. Each host compares its
own two builds. Both ran the [same bytecode and inputs](saved/limb/inputs).
The regular binary, the launcher flags and the default child setting
are unchanged.

## Warm results on limb

Times are median microseconds per job with child saving off.
The last two columns report paired throughput changes at each setting.
They use ratios within matched launches, so they can differ from the
ratio of the displayed medians.

| Job | Before | Integrated | Child off | Child on |
|---|---:|---:|---:|---:|
| Five reports, 12 readings | 280.34 | 141.82 | +97.0% | +98.0% |
| Five reports, 48 | 441.81 | 366.94 | +21.3% | +20.2% |
| Five reports, 80 | 554.55 | 563.75 | -1.5% | -2.0% |
| Five reports, 96 | 631.16 | 641.75 | -1.7% | -1.6% |
| One report, 12 | 247.00 | 93.10 | +165.3% | +164.9% |
| One report, 96 | 574.25 | 583.98 | -1.0% | -0.2% |
| Shuffled search, 32 | 160.09 | 69.55 | +129.4% | +144.3% |
| Shuffled search, 256 | 505.84 | 526.45 | -4.6% | +38.1% |
| Mixed services | 25114 | 20345 | +23.1% | +33.8% |
| Echo services | 10499 | 10467 | -0.1% | +0.4% |
| through_fair | 33.57 | 34.14 | -2.0% | -1.4% |
| Forest Part One | 461.39 | 458.62 | +1.5% | +0.3% |
| Forest Part Two | 5406.86 | 5367.56 | +0.6% | +0.6% |
| Mixed run-length encoder | 498.58 | 471.16 | +1.0% | +1.3% |

The [five reports](panel.nv) rotate among five functions in one actor.
Both settings committed 1,343 direct calls in the final short job and
zero in the long job. The 256-key search with saving enabled kept
the direct loop through warmup. It saved 812 children in the last
job and took 353.81 us versus 490.56 us before integration. The default
setting still pays for unsuccessful probes on that workload.

The services exchange 16,384 requests in 256 rounds. Half the mixed
servers use the same search helper and half echo. Use the echo control
when interpreting these results. The selector cannot accelerate plain
message exchange. The mixed service collected 932 times on both builds.
The short and long report counts were 26 and nine on both. No timed
collection failed.

### Runnable peer latency

These are pooled p99 waits from a second actor yielding until it is
dispatched again, with the root runnable. Times are microseconds.
The peer instruments are separate from the throughput builds.

| Job | Off, before / integrated | On, before / integrated |
|---|---:|---:|
| Five reports, 12 | 2.083 / 1.500 | 2.000 / 1.500 |
| Five reports, 48 | 2.000 / 2.000 | 1.958 / 1.958 |
| Five reports, 96 | 0.625 / 0.708 | 0.625 / 0.708 |
| Heavy search | 0.583 / 0.583 | 0.583 / 0.375 |

The 96-reading increase is two 24 MHz ticks. The short and long
comparison here starts at the committed runtime. Prior cutoff trials
compared two versions already using five entries.

## AMD64 fallback

The [activity check](saved/zombie/activity) recorded compiled calls
and zero direct commits or saved children, even with both requested.
The [grant test](saved/zombie/checks) saw no adaptive caches on zombie.
The [same test on limb](saved/limb/checks) exercised four caches and
3,639 moving collections with live history in each child mode.
AMD64 shares the executor and compiler data structures, including
eight additional bytes per function for the call table.

The first 12 pairs showed small losses. A second 24-pair series
reproduced them. Five reports lost 0.85% throughput at 12 readings
and 0.65% at 96. Heavy search lost 1.00%, the short single report
and through_fair each lost 1.43%, and echo lost 2.23%. The single
long report's peer p99 rose from 2.60 to 2.70 us in the repeat.
The selection policy never ran on this machine. These measurements
include changes to shared code and data layout. They do not isolate
the cause. Investigate that cost separately before extending the
selector to another backend.

## Method and replay

Each launch uses 24 workers and keeps the code arena warm. The worker
timer covers first root dispatch through root completion, including
intervening actors, GC and input. Average the last four workers per
launch and take the median across 12 launch pairs. Reverse order each
round and across child settings. AMD64 times the default setting.
Peer waits use the last four workers with a separate histogram,
one ARM64 tick or a 50 ns bucket on AMD64. [All samples summarized](summary)
include cold first workers, GC, largest live heap in words, growth of
the host allocation high-water mark in bytes, final direct commits
and saved children. The brackets give order-statistic intervals of
at least 95% for individual median changes assuming independent pairs.
They do not account for multiple comparisons.

Both machines passed the full ordinary and JIT-enabled suites and
`mk jit-check`. All answers matched the interpreter. Reductions matched
exactly outside the services. Scheduling changes empty receive counts.
Subtracting three reductions per empty wait in separate runs left
24,879,807 for mixed and 971,495 for echo across both builds and hosts.
No observed peer charge exceeded 1,001 including the existing split
instruction rule.

Run from the project root on limb with the original private Forest
file in `input`, a fixed ARM64 kernel and the baseline in git/fs.
The optional second argument names a trusted CPU host with /mnt/term.
It receives a copy of the input, bytecode and build sources. Choose a
new scratch path for each run.

```rc
rc bench/runs/m39-integrated/replay.rc /tmp/nervous-check39
rc bench/runs/m39-integrated/replay.rc /tmp/nervous-check39-z zombie
```

Retrieve the two saved directories from limb into sibling directories
named limb and zombie. Run `python3 report.py /path/to/their/parent`
or `python3 report.py` here for the archived results. Remove only the
private scratch paths on the participating hosts after verification.
