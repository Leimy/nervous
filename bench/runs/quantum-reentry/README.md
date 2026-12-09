# Resuming arithmetic after a scheduler yield

On December 7, 2026, limb (9front/arm64) and zombie (9front/amd64) compared the previous executor with two ways to resume fast dispatch at an actor’s saved PC. The selected implementation requires a verified counted-loop descriptor on the current function. A broader prototype also attempted fast dispatch in other functions. Both used the existing interpreter and identical saved bytecode. [Executor](../../../lib/exec.c) · [Previous compiler experiment](../tuple-projection/README.md)

## Equal-work arithmetic

The two 70-million-iteration modules differ only in whether two self-moves occur immediately before or after a call. Each returns 140,000,000 with 560,000,081 reductions and zero collections. The table gives median elapsed milliseconds for the stock and selected executors. Each series used one scheduler and 12 paired rounds after warmup, with all four arithmetic arms balanced for order. Timing covers execution, including GC and input reads where applicable.

| Host and series | Moves before call, stock → selected | Moves after call, stock → selected | Median paired difference between layouts, stock → selected |
|---|---:|---:|---:|
| limb | 85.434 → 61.806 | 74.691 → 61.608 | +10.610 → −0.020 ms |
| limb, repeat | 86.029 → 63.065 | 75.476 → 62.561 | +10.026 → +0.013 ms |
| zombie | 290.424 → 246.748 | 267.916 → 247.008 | +22.458 → −0.527 ms |

The selected executor was faster than stock in every pair for both layouts on both hosts. On limb, moving the two instructions before the call put 560,000 scheduler resumptions at the multiplication. General dispatch executed the multiply and remainder 560,000 times each on stock and zero times on the selected executor. Both batched exactly 69,439,999 iterations. The counters came from separate instrumented runs. [Stock counters](limb-stock-pad.profile) · [Selected counters](limb-scoped-pad.profile)

## Application controls

On limb, direct prime-count through 250,000 took **29.401 ms stock, 27.015 ms broad, and 27.372 ms selected**. The selected path saved 7.19% in paired time and won all 12 comparisons with stock. Every arm returned 22,044 with 73,238,495 reductions and zero collections. Each of the six arm orders ran twice. [Prime trials](limb-prime.trials)

The table gives the median within-pair change in elapsed time against stock. Negative values mean less time. Two limb series and one zombie series used fixed saved bytecode. Foggy Forest used its private input on limb.

| Workload | Selected, limb first / repeat | Selected, zombie | Broad, limb first / repeat | Broad, zombie |
|---|---:|---:|---:|---:|
| Hill Climbing, 64×64 AVL | +0.31% / +0.23% | −0.72% | +0.73% / +0.80% | −0.99% |
| Foggy Forest, part 2 | −0.08% / −0.01% | — | +0.32% / +0.89% | — |
| Ring, 200,000 hops | −0.26% / +0.24% | −0.36% | +1.03% / +1.78% | +2.70% |

The broad prototype slowed the ring in all 12 zombie pairs. The selected implementation split that comparison 6–6. Its benefit was concentrated in the arithmetic workloads. The full native suites passed on both hosts. The executor regression compares every yield against traced dispatch for budgets from 1 through 32, including register contents, PC, reductions, arithmetic faults, and forced collection. [Executor regression](../../../tests/process/exectest.c)

## Checking the samples

A clean build from the updated limb checkout reproduced the arithmetic result. In its two series the selected medians for the two layouts were 61.32 / 61.46 ms and 62.01 / 61.81 ms. Paired changes in Hill, Forest and ring ranged from −0.08% to +0.64%. Prime-count improved from 28.80 to 27.05 ms and won all 12 pairs again. [Clean build](limb-clean.trials) · [Repeat](limb-clean-repeat.trials) · [Prime-count](limb-clean-prime.trials)

The files include the warmup and every timed row. From this directory run `python3 audit.py limb-scoped.trials`, `python3 public-audit.py zombie-scoped.trials`, and `python3 prime-audit.py limb-prime.trials`. Apply the same host-specific audit to the broad and repeat files. The checks enforce complete trial order, positive elapsed times, expected answers, reduction totals and collection counts.

| Executor | limb | zombie |
|---|---|---|
| Selected | [First](limb-scoped.trials) · [Repeat](limb-scoped-repeat.trials) | [Trials](zombie-scoped.trials) |
| Broad prototype | [First](limb-broad.trials) · [Repeat](limb-broad-repeat.trials) | [Trials](zombie-broad.trials) |

[limb audit](audit.py) · [zombie audit](public-audit.py) · [prime audit](prime-audit.py)

