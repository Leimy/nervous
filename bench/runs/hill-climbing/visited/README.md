# Dense visited sets for Hill Climbing on limb

Replacing the solver’s persistent AVL visited map with one byte per cell reduced end-to-end time from 128.38 to 66.24 ms on the same 64 × 64 grid. A packed bitset took 68.20 ms. Both dense sets won all 18 matched blocks against the AVL map. The byte set beat the bitset in all 18. [Raw trials](trials) · [Numerical audit](analysis.txt)

## End-to-end results

| Visited representation | Median ms | Middle 50%, ms | Reductions | Managed collections | Largest collected live heap, words |
|---|---:|---:|---:|---:|---:|
| Persistent AVL map | 128.38 | 128.12–128.56 | 16,506,818 | 581 | 25,337 |
| One byte per cell | 66.24 | 65.97–66.68 | 7,164,961 | 1,253 | 4,017 |
| One bit per cell | 68.20 | 67.95–68.42 | 7,786,542 | 1,289 | 1,964 |

The median within-block speedups were 1.94× and 1.88× respectively. The comparison uses the AVL control timed in the same blocks. The earlier profiling session’s baseline was 134.07 ms. [Original profile](../README.md)

## Where the time went

A separate diagnostic timed every selected solver-to-library call and each managed collection. The entries below are median elapsed milliseconds measured directly in that binary. Library timings exclude overlapping GC and include descendants. The end-to-end results above use the production executor with only a frontend timer.

| Representation | Visited lookups | Visited inserts | GC | Grid cell lookups | FIFO |
|---|---:|---:|---:|---:|---:|
| AVL | 19.75 | 47.14 | 4.36 | 38.33 | 1.73 |
| Byte | 3.17 | 2.39 | 4.82 | 37.76 | 1.80 |
| Bit | 6.03 | 2.39 | 3.55 | 38.01 | 1.81 |

The largest saving came from inserting into the visited set. Both dense versions rebuild an immutable binary when marking a new cell. On this input the byte payload is 4,096 bytes and the packed payload is 512 bytes. The packed version spends more time on reads to locate and test the bit. Both increased collection frequency and reduced the live heap. GC time stayed under 5 ms in all three. The byte version is the fastest here. Its copy cost grows with the grid size, so this measurement does not establish a crossover on larger inputs.

## Controls and verification

Limb, arm64, one scheduler, ordinary inline GC, counted loops enabled. Runtime source was commit `06250a32d95173af7006f9937774a95d9a5c4ef9`. The unchanged AVL bytecode and input matched the original study’s SHA-1. The dense sources were generated from the same solver by substituting the visited module and giving its constructor the cell count found by the endpoint scan. Both retained the original grid, FIFO, elevation checks and neighbor order. The bytecode modules include their own visited implementation. [Fixture hashes](modules.sha1) · [Byte set](byteseen.nv) · [Bitset](bitseen.nv)

After warmup, each group of six matched blocks used all six possible orders. There were 18 blocks for timing and six separate blocks for attribution. Every measured run returned `${126, 63}` and reported zero failed collections. Each diagnostic counted 16,126 visited lookups, 4,096 inserts, 8,193 queue calls and 4,095 neighbor enumerations. Three untimed traces had the same dequeue order and distance for every cell. The runner also checked each distance against the analytical distance from the goal and exercised the puzzle sample, a 26-cell path ending in a partial bitmap byte, and an unreachable start. [Trace hashes](traces.sha1) · [Runner](series.rc)

## Reproduction

On limb, from the Nervous root, supply a fresh directory under `/tmp/nervous`. The build script mounts the benchmark-only modules in its private namespace and reuses the parent study’s timer and profiler. The production example and language runtime are unchanged.

```rc
root=`{pwd}
parent=$root/bench/runs/hill-climbing
study=$parent/visited
mkdir /tmp/nervous/hill-visited-replay && cd /tmp/nervous/hill-visited-replay
rc $study/build.rc $root $parent $study && rc $study/series.rc $root/tests/puzzles/hill.in
```

On a Python 3 host, put `trials`, `traces.sha1` and `audit.py` together and run `python3 audit.py`. [Build script](build.rc) · [Audit](audit.py)
