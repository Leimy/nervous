# M37 on zombie | AMD64 fallback

The integrated ARM64 change preserved AMD64 answers, total reductions
and ordinary JIT execution. Cold execution slowed by about 1% on
Forest and 0.6% on the mixed run-length encoder. The cause is open.
No direct native calls ran on this backend.

## Checks

Clean 6c builds compared [M36](../m36-amd64/README.md) at
`91bf7678942fe2c90970173d6d109de7cbe17764` with the integrated
[M37](../../../milestones/37-native-function-calls.md) tree.
Zombie passed `mk tests`, `mk jit-check` and the full `tests/run.rc`
with the JIT binary and both JIT switches enabled. The JIT checks
covered 221,648 grant boundaries and seven nested_fair bypass cases.
The rc driver now exits successfully after the optional ARM64 section.
Skipping it had left a false status on AMD64 after all checks passed.

The [guard checks](samples/guards.txt) compared the stock interpreter
with the loop JIT under its default call settings and again with
`nervous_direct=1 nervous_nested=1`. All four workloads ran native
batches and ordinary frame transitions. Direct completions, grid
links and retries stayed at zero. Forest returned 327 and 1242
(1,748,415 and 33,927,482 reductions), mixed spans returned 150897496
(1,664,073) and through_fair returned 64 (78,064). The span checks
also use an independent calculation for every run length.

## Timings

Median scheduler time in microseconds, one scheduler, loop JIT enabled,
AVL JIT off, normal GC. Both builds used the same saved bytecode and
inputs. Includes input, compilation during execution and GC. Excludes
process launch and module load. Cold here uses a fresh build of each
revision with only the one-shot nsec timer around nvmachinerun.

| Workload | M36 cold | M37 cold | Change | Paired extra us (95% interval) | M36 warm | M37 warm |
|---|---:|---:|---:|---:|---:|---:|
| Forest Part One | 2290.66 | 2315.06 | +1.07% | 21.11 (10.60 to 34.67) | 1636.68 | 1643.39 |
| Forest Part Two | 13734.44 | 13869.06 | +0.98% | 114.70 (72.73 to 175.44) | 13796.54 | 13861.16 |
| Mixed spans | 2116.67 | 2129.29 | +0.60% | 12.79 (2.88 to 19.66) | 1501.08 | 1507.98 |

The independent [cold run](samples/cold.tsv) used 64 matched pairs.
Fixed spans of 1, 4, 8, 16, 32, 64 and 128 pixels slowed by 0.29%
to 0.94% by median. The 128-pixel interval included zero.

The [first](samples/first.tsv) and [second](samples/second.tsv) series
used 48 pairs each with the M37 cache lifecycle and nsec timing.
Each process ran cold, reset its code cache once and ran twice warm
with fresh actors. The cold medians here also rose by 1.26%, 0.48%
and 0.66% respectively. Warm Forest split 48/96 wins in both parts
and both paired intervals included zero. Mixed spans took 6.66 us
longer warm (1.81 to 11.34 us). The GC, site, allocation and frame
counts matched. In two rows the native share differed by six reductions
without changing the total. All rows passed validation.

Execution order and reset position rotated. Round zero was checked and
excluded from timings. Warm pairs use the mean of each round's two warm
runs per build. Changes compare medians. Intervals resample the median
of paired differences 3,000 times and describe these runs on zombie.

## Reproduce

From the limb checkout, with the original Forest file in `input` and
a fresh scratch path on both hosts, run the following in rc. Substitute
the AMD64 host address as needed. The receiver uses /mnt/term.

```
mk nervous
d=/tmp/nervous-m37-recheck
rc bench/runs/m37-amd64/prepare.rc $d
rcpu -h 192.168.1.6 -c 'rc /mnt/term'^$d^'/send/accept.rc '^$d </dev/null
```

[Prepare](prepare.rc) takes the baseline from git/fs and compiles the
three modules once. [Acceptance](accept.rc) builds in scratch and runs
the suite, [guards](verify.rc), [paired series](series.rc) and
[independent timer](cold.rc). The two scratch trees include private
input. Remove only those trees after collecting results. Keep the three
TSVs under `samples/` beside [report.py](report.py) on a Python host
and run `python3 report.py`. Mode 0 is M36 and mode 1 is M37. Negative
savings indicate slower M37 execution. The report checks the original
Forest answers. The guard log records the generated mask hashes.

| File | SHA1 |
|---|---|
| input | 175c67530eaec99dc01a07505d768d4e6a7bfb01 |
| forest.nvb | 2c5782d1f13b9c440d8a51ca7253803d3863faa4 |
| loops.nvb | 72904c304fcee8cef9a01c06b0f4530228c7f177 |
| spans.nvb | 0850115c575f7d3d74b5cfc0e967a0f68722942f |
