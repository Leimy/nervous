# Automatic checked grid reads in native packs

Limb built the arm64 launchers. A disposable 9front VM ran one Nervous
scheduler with inline GC. Times include process startup, loading the saved
module, the solve, and exit. Each experiment discarded one warmup pair
and alternated order across 16 measured pairs. Every trial checked its answer.

| Program | Ordinary image, ms | Selected image, ms | Median paired time saved |
| --- | ---: | ---: | ---: |
| Forest Part One | 14.064 | 11.772 | 17.38% |
| Forest Part Two | 12.596 | 12.731 | -0.68% |
| Soft Serve Part Two | 1061.959 | 932.530 | 12.13% |

For Forest the control linked the same native objects against the ordinary
pack. Both packs recognized corners and tilted. The selected compiler also
specialized scan. Both runs executed 5,314 native iterations for Part One
and 865,270 for Part Two. For Soft Serve, both images ran under the same
nervous-jit with the AVL site active. Collections fell from 476 to 421.
Forest returned 327 and 1242. Soft Serve returned 8755174052.

The native checks on limb covered the competing actor, 24 reduction
boundaries, forced GC, grid selection and stable export from source and
saved images. The disposable VM passed the full regression suite with the
native launcher and the five focused AVL checks with the JIT launcher.
The per-launch measurements are in [trials.tsv](trials.tsv).

A separate run supplied the identical ordinary Forest bytecode to both launchers, including automatic selection and verification in the timed path.

main: 13.684 ms control, 11.345 ms selected (-2.363 ms paired).
part2: 12.223 ms control, 12.546 ms selected (+0.297 ms paired).

[Unmodified-image trials](load.tsv)

## Zombie verification

On 9front/amd64 both executors were built with 6c and 6l. Each pair used the same ordinary saved bytecode and input on one scheduler. Round zero warmed up the executors. The next 16 rounds alternated run order. Every answer matched.

| Workload | Off median | On median | Median paired time saved |
| --- | ---: | ---: | ---: |
| Forest Part One | 31.93 ms | 26.33 ms | 17.6% |
| Forest Part Two | 28.38 ms | 28.56 ms | -1.2% |
| Day 9 Part One | 1963 ms | 1840 ms | 6.2% |
| Day 9 Part Two | 3259 ms | 3007 ms | 7.9% |

Forest Part Two retained all 865270 native iterations. Both Day 9 entries improved in every pair with interpreted AVL lookup on amd64. The ARM64 Day 9 comparison used the AVL JIT. The full suite and native checks passed. [Trials](amd64/trials.txt) · [Native checks](amd64/native-check.log) · [Full suite](amd64/suite.log)
