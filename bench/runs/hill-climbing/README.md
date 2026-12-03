# Hill Climbing on limb

The committed Hill Climbing solver took **134.07 ms** on a fixed 64 × 64 input on limb (9front/arm64). The middle half of 16 baseline trials ran in 133.09–135.16 ms. The visited set accounted for about 70.7 ms, grid cell lookups for 40.1 ms, managed collection for 4.3 ms, and the FIFO for 1.8 ms. [Raw trials](trials) · [Numerical audit](analysis.txt)

## Workload

The input has 4,096 cells. Column zero is at elevation `a`. Each step right rises by one until `z`, then stays level. The start is in the top left and the goal is in the bottom right. A reverse breadth-first search reaches the nearest low cell after 63 steps and the start after 126. The start is the unique farthest cell in Manhattan distance, so the solver must visit every cell. All 64 measured executions returned `${126, 63}`, charged 16,506,818 reductions, and reported 581 managed collections with zero failures. [Input generator](fixture.awk) · [Input and saved-module SHA-1](hashes)

## Where the time went

These are medians from the diagnostic that timed every selected solver-to-library call. Percentages use that run’s measured wall time. Milliseconds apply each share to the matching block’s baseline time. Each row is calculated independently.

| Operation | Calls per run | Estimated baseline ms | Share |
|---|---:|---:|---:|
| Visited set, insert | 4,096 | 49.59 | 36.93% |
| Visited set, lookup | 16,126 | 21.07 | 15.68% |
| Grid cell lookup during search | 20,222 | 33.49 | 24.97% |
| Grid cell lookup during endpoint scan | 4,097 | 6.62 | 4.92% |
| Neighbor enumeration | 4,095 | 2.87 | 2.14% |
| FIFO creation, push, pop and internal reversal | 8,193 | 1.81 | 1.35% |
| Managed GC | 581 | 4.32 | 3.23% |
| Reading and building the grid | 1 | 1.99 | 1.49% |
| Remaining solver, VM and scheduling work | | 12.43 | 9.26% |

Grid lookups include coordinate checks and conversion, the grid’s internal row-map search, and extracting the byte. The visited-set rows measure the solver’s own persistent AVL map. The queue row measures work inside FIFO calls. Constructing a queue item or staging an argument tuple in the caller falls in the remaining time. Library calls include their descendants and subtract overlapping GC. The read row also includes time waiting for the input actor. GC measures root enumeration and collection in `nvexeccollect` on managed heaps. Allocation during ordinary execution is charged to the operation doing it.

The most promising next comparison is an alternative visited-set representation for dense integer cell IDs. Keep the FIFO, grid, traversal order and input fixed, and check the answer and traversal counts. Insert alone consumed more time than all grid cell lookups combined. This experiment measured one grid shape and size.

## Controls

Source revision `06250a32d95173af7006f9937774a95d9a5c4ef9`, one scheduler, ordinary inline GC, counted loops enabled. All arms ran the same saved bytecode with the same file on the input device. Two clock reads in the frontend bracketed `nvmachinerun` in each binary. This interval includes input, endpoint scanning and search. Compilation, module loading and CLI startup precede it.

After one warmup per arm, 16 matched blocks cycled four balanced arm orders. The baseline linked the production executor. A separate diagnostic executor timed every managed collection and either zero, a seeded sample of one in sixteen, or every selected call. The arm64 `cycles()` reads the virtual counter. Each run calibrated it against `nsec()` over the same interval. Call timers start inside the ordinary call handler and stop after restoring the caller frame, including through tail calls. [Probe](profile.h) · [Executor instrumentation](probe.awk) · [Timer](timer.awk)

The diagnostic executables ran 2.4–2.6% faster than baseline in the median paired comparison, including the GC-only control. Treat the milliseconds as estimates. Sparse and full timing put the visited set at 52.59% and 52.62%, grid cell lookups at 30.08% and 29.90%, and the FIFO at 1.36% and 1.35%. The GC-only control put managed collection at 3.25%. [All medians and interquartile ranges](analysis.txt)

## Reproduce on limb

From a source tree at the revision above, use a fresh scratch directory. `mk nervous` builds native objects in the source tree. The runner builds both measurement binaries in scratch.

```rc
root=`{pwd}
study=$root/bench/runs/hill-climbing
mkdir /tmp/nervous/hill-replay && cd /tmp/nervous/hill-replay
rc $study/build.rc $root $study && rc $study/series.rc
```

To recompute the tables, copy `trials` and `audit.py` into one directory on a host with Python 3 and run `python3 audit.py` there. [Build script](build.rc) · [Trial runner](series.rc) · [Audit script](audit.py)
