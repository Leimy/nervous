# M37 | Integrated ARM64 direct calls on limb

The opt-in loop JIT now links eligible compiled callers to generated
leaves. The default launcher is unchanged. See [how to use it](../../../tools/jit/README.md#direct-calls-on-arm64)
and [M37](../../../milestones/37-native-function-calls.md).

## Matched timings

Median microseconds, one scheduler, two series of 48 measured pairs.
For Forest and encoding, off sets `nervous_nested=0` and keeps leaf
calls available. For the call-heavy control, off sets `nervous_direct=0`.
On uses the defaults inside `nervous_loopjit=1`. Each pair uses the
same executable, bytecode and input.

| Workload | Cold off | Cold on | Warm off | Warm on | Warm wins | Warm direct commits |
|---|---:|---:|---:|---:|---:|---:|
| Forest Part One | 1005.48 | 785.52 | 703.14 | 486.15 | 96/96 | 1255 |
| Forest Part Two | 5915.98 | 5961.12 | 5606.20 | 5597.49 | 53/96 | 0 |
| Mixed spans | 952.45 | 875.14 | 647.40 | 573.32 | 96/96 | 689 |
| 1 pixel | 4402.92 | 2420.22 | 3792.95 | 2024.14 | 96/96 | 12282 |
| 4 pixels | 1675.10 | 952.37 | 1348.96 | 632.46 | 96/96 | 3068 |
| 8 pixels | 1047.60 | 749.16 | 762.10 | 470.35 | 96/96 | 1488 |
| 16 pixels | 824.12 | 710.02 | 557.17 | 450.51 | 96/96 | 765 |
| 32 pixels | 828.29 | 805.48 | 524.74 | 466.04 | 96/96 | 0 |
| 64 pixels | 730.54 | 707.18 | 434.42 | 425.90 | 54/96 | 0 |
| 128 pixels | 693.96 | 703.29 | 416.25 | 406.44 | 61/96 | 0 |
| through_fair | 274.10 | 239.98 | 156.18 | 78.24 | 96/96 | 919 |

Warm Forest Part One saved 30.9% and went from ten collections to
eight. The paired median saving was 216.59 us (95% bootstrap interval
208.02 to 220.58 us). Cold time fell 21.9%. Forest Part Two was a
control. Its paired warm difference was 11.76 us (-24.33 to 34.06 us).
It ran 0.8% slower cold with an interval spanning zero.

The [encoder](../m37-spans/spans.nv) saved 11.4% warm and 8.1% cold
on mixed data. Four-pixel runs were 2.13x faster warm. Helpers in the
32, 64 and 128 pixel cases all fell back. The 32-pixel run changed
scheduler behavior and collected nine times instead of ten. Its lower
time cannot be attributed to completed native calls.

## Validation

The full regression suite passed with both JIT switches enabled in
a clean scratch build. The JIT suite passed 221,648 existing boundaries,
1,256 leaf and 4,480 nested grant comparisons with moving GC. Direct
tests checked fallback on faults and frame limits, overlapping pauses,
tiny grants and a second actor. [AMD64 checks on zombie](../m37-amd64/README.md)
confirmed ordinary frame transitions and a small cold slowdown.

All runs agreed with the stock executor on answers and reductions.
Forest returned 327 and 1242 in 1,748,415 and 33,927,482 reductions
respectively. The leaf fixture returned 64 in 78,064 reductions.
The mixed encoder returned 150897496 in 1,664,073 reductions.
All recorded pauses balanced resumes.

## Reproduce

From the Nervous root on a fixed ARM64 kernel, with the same private
Forest input (SHA1 `175c67530eaec99dc01a07505d768d4e6a7bfb01`), run

```rc
mk jit-check
d=/tmp/nervous-m37-integrated-$pid
rc bench/runs/m37-integrated/run.rc $d
```

The [driver](run.rc) builds in scratch and reuses the M37 timing
launcher and [span inputs](../m37-spans/masks.rc). No experimental
compiler patches are applied. The timer surrounds scheduler execution
including input, computation and GC. It excludes process startup and
module load. Each process starts with cold code, resets the cache once
and runs twice warm with fresh actors. The ordinary CLI starts cold.
[Series order](series.rc) alternates both the reset position and the
mode order. Round zero is excluded. Each warm pair uses the average
of two runs per mode within a round.

Run `python3 report.py` beside [samples/limb.tsv](samples/limb.tsv)
and [samples/repeat.tsv](samples/repeat.tsv) to validate all rows and
calculate paired medians and intervals. A rerun leaves the two TSVs in
the scratch root. The [report](report.py) uses the [span study row
format](../m37-spans/README.md#reproduce), with the job name in column
two and the enabled flag in column three.
