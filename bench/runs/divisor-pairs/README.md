# Paired divisor search

On December 7, 2026, limb (9front/arm64) and zombie (9front/amd64) ran the same saved prime-count bytecode with one scheduler. The stock executor already resumed fast dispatch in functions with a verified loop. The change is in the divisor-search helper. For an even divisor, the remainder has the same low bit as the dividend. When that bit differs from the target remainder, only the odd divisor in a consecutive pair can match. The helper tests it once and advances both indices if the square bounds and scheduler budget permit. A possible match or partial pair goes through the existing single-step checks. [Executor contract](../../../docs/bytecode.md#searches-with-an-early-exit) · [Previous scheduler change](../quantum-reentry/README.md)

## Elapsed time

A fresh limb rebuild also won every prime-count pair in two more series. The paired time savings were 4.93% and 4.58% at 250,000, and 7.88% and 7.56% at one million. The square-threshold control took 2.94% and 2.84% more time in this build. [Clean trials](limb-clean.trials) · [Clean repeat](limb-clean-repeat.trials)

Each row gives median milliseconds before and after the change. The percentage is the median within-round elapsed-time change over 12 matched pairs, excluding warmup. Timing covers actor execution and excludes compilation, loading and final output. Both variants returned 22,044 primes through 250,000 and 78,498 through one million. Counts, reductions and collections matched in every trial.

| Host | Through 250,000 | Paired change | Through 1,000,000 | Paired change |
|---|---:|---:|---:|---:|
| limb | 26.670 → 25.040 | −6.10% | 136.417 → 123.958 | −9.03% |
| limb, repeat | 26.769 → 25.140 | −6.15% | 136.729 → 124.619 | −8.78% |
| zombie | 77.043 → 64.458 | −16.29% | 416.791 → 322.460 | −21.85% |

The new executor won every prime-count pair on each host. Native Erlang/OTP 29 on the Apple silicon Mac, with JIT and one online scheduler, ran the same trial-division recurrence in 27.581 ms and 184.064 ms. Each size had one warmup and 12 measured runs. That comparison includes the differences between macOS and the virtualized 9front environment. [Limb trials](limb.trials) · [Repeat](limb-repeat.trials) · [Zombie trials](zombie.trials) · [Erlang source](prime_ref.erl) · [Erlang trials](erlang.trials)

## Where the work went

In a separate untimed 250,000 run, the stock helper evaluated 9,459,001 remainders. The paired helper evaluated 170,961 in its single-step loop and 4,745,407 in its pair loop, 48.0% fewer in total. Both completed 9,356,617 of the 9,547,529 continuing iterations inside the helper and charged exactly 73,238,495 reductions across the whole program. At one million the workload required 496,964,366 reductions. Neither size collected garbage. The independent work model derives the continuing iterations and equality visits from the smallest factor of each composite and the square bound of each prime. [Stock counters](stock.counts) · [Paired counters](paired.counts) · [Work model](work-oracle.py)

The 200,000-hop ring was mixed. On limb its paired elapsed time rose by 0.59% and 2.18% in the first two series and fell by 0.49% in a third. On zombie it fell by 1.38%, with substantial trial-to-trial variation. Hill Climbing changed by +0.65%, +0.31% and −0.12% on limb and −1.93% on zombie. The parity-only and square-threshold controls are included in the full trial files. The third series also tested moving the pair logic into a separate C helper. Both placements won every prime-count pair against stock. At one million the separate helper took 0.93% more time than the selected placement and lost all 12 direct pairs. [Three-way placement trials](limb-placement.trials)

The full native regression suites passed on both architectures. The executor fixture compares each yield and collection with traced, single-instruction dispatch. It tests nonzero target remainders for all four parity combinations, the actual matching divisor, boxed overflow and zero division. At the divisor header it varies all eight incoming visit remainders against budgets 1–32 and also exercises large unsigned budgets. [Executor regression](../../../tests/process/exectest.c)

## Checking the results

Run these commands in this directory with Python 3. Each timing audit checks the expected run order, answers and work counts before calculating its medians.

```sh
python3 audit.py limb.trials
python3 audit.py limb-repeat.trials
python3 audit.py zombie.trials
python3 placement-audit.py limb-placement.trials
python3 erlang-audit.py erlang.trials
python3 work-oracle.py
python3 diag-audit.py stock.counts
python3 diag-audit.py paired.counts
```
