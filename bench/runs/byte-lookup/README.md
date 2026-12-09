# Indexed byte patterns and conjunctive guards on limb

Foggy Forest took 10–11% less time and Hill Climbing took 4% less time after recompiling the original sources. Two compiler changes contributed. A clause guard with a chain of `and` tests branches on each conjunct. A pattern of the form `<<_:offset/binary, byte:8, _/binary>>`, with a bound offset and a fresh byte binding, compiles to one checked `binbyteat` instruction. Both rules apply to user code and library code. [Instruction semantics](../../../docs/bytecode.md)

## Measurements

Median milliseconds on limb (9front/arm64), December 8, 2026. Each series had one warmup and 12 measured rounds per workload and build. Arm and workload order were balanced and reversed for the second series. The final column is the median percentage of elapsed time saved within matched rounds. [First series](one.trials) · [Second series](two.trials)

| Workload | Series | Stock | Old bytecode on new VM | Guard change only, new VM | Both changes, new VM | Paired saving vs stock |
|---|---:|---:|---:|---:|---:|---:|
| Forest, prepared search | 1 | 260.613 | 255.859 | 235.671 | 232.126 | 10.43% |
| | 2 | 261.220 | 257.504 | 237.047 | 233.092 | 10.84% |
| Forest, input through answer | 1 | 265.046 | 264.299 | 242.833 | 239.263 | 9.86% |
| | 2 | 268.969 | 264.648 | 243.654 | 239.999 | 10.81% |
| Hill, 64×64 AVL traversal, input through both answers | 1 | 79.123 | 78.380 | 76.703 | 76.083 | 4.05% |
| | 2 | 79.658 | 78.650 | 76.998 | 76.380 | 4.10% |

On the same executable, recompiling just the guards saved 7.92–7.98% on prepared Forest. Adding the byte instruction saved a further 1.64–1.69%. Hill saved 1.85–2.12% from the guards and another 0.80–0.98% from the byte instruction. Both incremental changes won all 24 paired rounds for each workload. The new executable also ran the old modules a little faster. The old-bytecode control measures that difference separately from the compiler changes.

Forest found 1,242 squares with every arm. The prepared search went from 39,142,355 to 35,651,459 reductions with 198 collections throughout. Hill returned 126 and 63, went from 10,986,852 to 10,714,999 reductions and collected 563 times in every arm. Fresh one-scheduler processes ran the saved modules. The clock covered actor execution, including input parsing for the two end-to-end cases. The prepared Forest entry received its grid before timing began. Loading bytecode, printing answers and process startup were outside the clock.

## Comparison with the whole-lookup experiment

The earlier research executor recognized both complete `bytegrid.get` functions and the index helper. A checked C block took about 183–184 ms on prepared Forest and 72–73 ms on Hill. Equivalent prelinked ARM64 was within 0.21% of C in the repeated prepared workloads. The two general compiler rules recover roughly a third of that Forest time saving and two fifths of the Hill saving, comparing reductions in elapsed time relative to each experiment's own stock control. The general rules leave argument handling, tuple operations, calls and returns in the interpreter.

An independent count on the same input found 865,270 visited tree pairs. Within the pair loop, 249,603 pass the first two guards and request the grid height, 184,875 reach the first corner lookup and 13,425 reach the second. The saved code for `tilted` constructs an argument tuple and calls for each of these operations. That gives a loop-scale code generator 447,903 calls on this input where it could inline simple operations, in addition to keeping the list cursor, coordinates and count in registers across iterations. These counts identify opportunities. They do not assign elapsed time to calls.

The earlier same-input proper-list Erlang run on the Mac took 7.823 ms for prepared Forest. The new 232–233 ms median is about 30× that reference. The two runtimes were measured on different operating systems and in different sessions. This comparison establishes the application gap. It does not divide it between the JIT, the VM and operating-system overhead.

## Reproduce

Use the pre-change Nervous tree for stock, the updated tree for the candidate, and a third build for the guard-only compiler. Starting from a copy of the candidate, restoring the stock `lib/patbc.c` before building gives the guard-only compiler's instruction selection. For a replay from this working tree alone, apply `patch -p 0 $record/stock.patch` in a separate copy of the candidate to reconstruct the seven stock source files, then compare their hashes with `stock.sha1`. The working tree included earlier performance work after Git revision `4ba458d`. Keep the application sources and Nervous libraries identical in all three trees. The file hashes identify the stock implementation, three sets of emitted modules, input and executables actually measured. [Stock sources](stock.sha1) · [Measured fixtures](lookup-fixture.sha1)

On limb, build each tree with `mk nervous`. In a fresh writable directory, with absolute paths and the original Day 3 grid:

```rc
record=/usr/dave/work/nervous/bench/runs/byte-lookup
rc $record/lookup-prep.rc $stock $candidate /usr/dave/work/nervous/input $guard
rc $record/lookup-bench.rc 1 >one.trials
rc $record/lookup-bench.rc 2 >two.trials
```

On the host, run `python3 lookup-audit.py one.trials two.trials`. The audit checks all 312 rows, the order of the four arms, all three answers and stable per-arm work counts. The preparation script verifies the private Day 3 input by hash and generates the Hill fixture. [Preparation](lookup-prep.rc) · [Runner](lookup-bench.rc) · [Audit](lookup-audit.py)

## Regression coverage

The complete ordinary suite passed on limb in the updated working tree. The executor test yields immediately before the indexed read, forces moving GC, then gives the actor one reduction. It checks the program counter, aliased destination and an already-active binary cursor on both the hit and miss paths. The grid and guard fixtures also passed from source and saved bytecode under forced inline and offloaded collection. The two whole-suite forced-GC runs were interrupted during the unrelated Rhythmic Factory part-two search. [Executor test](../../../tests/process/exectest.c) · [Grid cases](../../../tests/puzzles/grid-lookup.nv) · [Guard cases](../../../tests/frontend/guard-and.nv)
