# Allocating recursive returns on limb

The same ARM64 executable ran each saved image with
`nervous_rebuild=0` and `nervous_rebuild=1`. Other JIT settings were
identical. One scheduler used a quantum of 1,000 reductions. Each
comparison alternated order across 12 blocks. Each process timed five
fresh actors from spawn through completion, excluding image loading.
Medians use the last four actors in each block, 48 per mode.
Construction and fold workloads use 4,096 sequential keys.

| Workload | Off ms | On ms | Speedup | Loop JIT reduction share, off to on |
|---|---:|---:|---:|---:|
| Ascending | 11.257 | 5.550 | 2.03x | 0.85% to 60.04% |
| Descending | 11.008 | 5.471 | 2.01x | 0.86% to 59.70% |
| Mixed keys and updates | 20.450 | 13.185 | 1.55x | 1.68% to 63.04% |
| Replacements | 9.291 | 3.902 | 2.38x | 1.82% to 80.59% |
| Build and one fold | 11.257 | 5.557 | 2.03x | 3.42% to 60.96% |
| Build and 256 folds | 25.886 | 20.200 | 1.28x | 82.34% to 89.47% |

All 72 block comparisons favored the compiler. Ascending builds were
20 microseconds above the 5.53 ms estimate. Individual warm times ranged
from 5.127 to 5.824 ms, with 21 of 48 below 5.53 ms. The cost of the
256 passes estimated by subtracting construction barely moved, from
14.629 to 14.650 ms. The improvement came from building the map.

Answers, reduction counts, dispatch counts and collections agreed.
Ascending construction took 3,878,030 reductions, 3,889 dispatches
and 16 collections. The complete fold returned 6,444,023,808 with
32,196,238 reductions, 32,207 dispatches and 17 collections. Complete
printed trees also matched. In [trials.tsv](trials.tsv) the native
reduction, descent and return columns cover the whole process. Other
work counts are per task. Reduction share is not a measure of elapsed time.

## Reproduce on 9front ARM64

Run in the project root with the [JIT prerequisites](../../../tools/jit/README.md).
The script reuses the [height experiment's driver and inputs](../height/README.md).
It builds in a fresh directory under `/tmp/nervous` and removes it on success.

```rc
d=bench/map-build/rebuild
mkdir -p /tmp/nervous
rc $d/run.rc >/tmp/nervous/rebuild.tsv
awk -f $d/report.awk /tmp/nervous/rebuild.tsv
```

## Independent native Erlang comparison

[Eight more blocks](otp.tsv) alternated limb and native macOS OTP 29
with the BEAM JIT and `+S 1:1` on the same Mac. Both built incrementally,
storing three times each key. Nervous traversed in order. Erlang used
either `maps:fold/3` on the map or one reused ordered iterator. The sum
is order independent. Each process ran five tasks per case, excluding
the first from the medians. Nervous includes root spawn and Erlang
starts its timer inside the monitored task. The order column records
the sequence of cases within each block, starting at zero.

| Passes | limb ms | Erlang unordered ms | Erlang ordered ms |
|---:|---:|---:|---:|
| 0 | 6.725 | 0.598 | 1.237 |
| 1 | 6.689 | 0.685 | 1.517 |
| 256 | 19.648 | 20.193 | 70.625 |
| 512 | 33.822 | 39.605 | 140.348 |

The first limb case in each block was always a short case. It ran
more slowly even after the first task was excluded. We kept all
samples. The longer cases came later. At 256 passes limb beat unordered
Erlang in six of eight blocks, a narrow lead. At 512 it won all eight.
Erlang still built the map much faster. The map representations, OS
and compilers differ, so these results describe the complete workloads.

## Small tuple helpers on limb

The [standalone tuple compiler](../../../tools/jit/recursive.md#small-tuple-helpers-on-arm64)
runs alongside the recursive rebuild compiler. The earlier profile
attributed roughly [1.19 ms](../rebuild-profile/README.md) to
`maps.node` for ascending inserts. The matched experiment saved
1.035 ms per build. This is a change in end-to-end time, including
effects on dispatch and the next return.

Run from the project root on a fixed ARM64 kernel.

```rc
d=bench/map-build/rebuild
mkdir -p /tmp/nervous
rc $d/run.rc tuple >/tmp/nervous/tuple-$pid.tsv
awk -f $d/report.awk /tmp/nervous/tuple-$pid.tsv
```

With the `tuple` argument both modes enable recursive rebuild and
toggle only `nervous_tuplejit` in one executable. Without arguments
the driver disables standalone tuple compilation and toggles recursive
rebuild for the original comparison. The [tuple trials](tuple.tsv) use
the same saved images, one scheduler, 1,000 reductions, alternating
order and 48 warm samples per mode per workload. The final column counts
standalone tuple returns over all five tasks in the process.

| Workload | Off ms | On ms | Reduction in time | Native share of reductions, off to on |
|---|---:|---:|---:|---:|
| Ascending | 5.458 | 4.423 | 19.0% | 60.04% to 77.99% |
| Descending | 5.387 | 4.431 | 17.7% | 59.70% to 78.10% |
| Mixed keys and updates | 13.214 | 12.451 | 5.8% | 63.04% to 72.14% |
| Replacements | 3.937 | 3.714 | 5.7% | 80.59% to 85.50% |
| Build and one fold | 5.445 | 4.503 | 17.3% | 60.96% to 78.42% |
| Build and 256 folds | 19.949 | 19.004 | 4.7% | 89.47% to 91.63% |

All 72 paired block medians favored tuple compilation. Complete trees
matched, as did answers, reductions, dispatch counts and collections.
Each ascending build used 3,878,030 reductions, 3,889 dispatches and
16 collections. Mixed keys still spend time in interpreted comparisons.

## Structured keys on limb

Run from the project root on ARM64 with the same prerequisites.

```rc
d=bench/map-build/rebuild
mkdir -p /tmp/nervous
rc $d/run.rc term >/tmp/nervous/term-$pid.tsv
awk -f $d/report.awk /tmp/nervous/term-$pid.tsv
```

Both modes use recursive rebuild and standalone tuple helpers. Only
`nervous_termjit` changes. The original and `tuple` experiments explicitly
disable it. The [first sweep](term.tsv) and [repeat](term-repeat.tsv)
each used 12 alternating blocks, the same saved images and one
1,000-reduction scheduler. Each row times five fresh actors in one
process. Warm medians exclude the first actor, giving 48 samples per
mode per sweep. The last two columns count committed general comparisons
and their visits across all five actors.

| Workload | First off ms | First on ms | Repeat off ms | Repeat on ms |
|---|---:|---:|---:|---:|
| Ascending | 4.659 | 4.699 | 5.009 | 5.039 |
| Descending | 4.630 | 4.601 | 4.989 | 4.968 |
| Mixed keys and updates | 13.190 | 9.286 | 14.131 | 9.940 |
| Replacements | 3.891 | 3.889 | 4.181 | 4.210 |
| Build and one fold | 4.748 | 4.746 | 5.069 | 5.062 |
| Build and 256 folds | 20.285 | 20.231 | 21.820 | 21.840 |

The mixed workload inserts 4,096 permuted integer and tuple keys,
updates them and folds once. It improved in all 24 pairs. End-to-end
time fell 29.6% and 29.7%, despite a shift in absolute times. Native
reduction coverage rose from 72.14% to 84.05%. Each task returned
8,390,656 with 6,166,974 reductions, 6,184 dispatches and 34 collections.
Each five-task process committed 231,717 general comparisons with
648,901 visits and zero limit exits. Full printed trees matched.

All integer-only controls stayed within 1% of their paired mode medians.
Ascending inserts were slightly slower in both sweeps (40 and 30 us),
winning 10 of 24 block comparisons. The [compiler](../../../tools/jit/recursive.md#structured-keys-on-arm64)
still handles two small integers directly. No control used the general
comparison path.
