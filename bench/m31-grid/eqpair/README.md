# Comparing a tagged function result with a literal

On limb (9front/arm64), the compiler emitted four `eqpair` instructions for the unchanged Foggy Forest example. The read-only input was the 141×141 Day 3 map. Every timed run found 1,242 squares. The baseline was the working compiler and executor before this change. The executor control ran the baseline saved module on the revised executor. The final arm ran recompiled bytecode on that same revised executor.

| Interval | Previous compiler and executor | Previous bytecode, new executor | Recompiled, new executor | Median paired saving from previous build |
|---|---:|---:|---:|---:|
| Prepared search | 292.290 ms | 289.853 ms | 277.103 ms | 5.10% |
| Input through answer | 300.125 ms | 296.184 ms | 283.804 ms | 5.12% |

The recompiled program won all 12 measured blocks in both intervals. Prepared collections fell from 312 to 198 and reductions from 43,006,604 to 42,213,404. Input-through-answer collections fell from 2,167 to 2,053. Old bytecode kept its original reduction and collection counts. The most recent separate native Mac OTP JIT run measured 7.183 ms on the prepared grid.

The paired change compares times within each block. Each of the six arm orders ran twice after warmup, with one scheduler and ordinary GC. The prepared interval starts with the flat grid in memory. The input interval includes the normal reader and grid construction. Both exclude compilation, VM startup and result printing. The example and grid library are identical across arms. A one-line entry wrapper supplies the initial empty list for the prepared interval.

The compiler avoids building the literal comparison tuple. When a callee returns a newly constructed pair directly to that comparison, the executor also avoids allocating the result tuple. Callers that use the tuple still receive it. The ordinary equality traversal counts the same visits and observes the same work ceiling. [Instruction, scope and fallbacks](../../../docs/bytecode.md#tagged-result-equality)

## Repeat on limb

Build the old and revised trees with `mk nervous` in each. From a fresh scratch directory, supply both absolute tree paths and the local Day 3 input to the setup script. The timing frontend is linked against each tree's native objects. The saved modules come from the corresponding compiler.

```rc
rc /path/to/new/bench/m31-grid/eqpair/setup.rc /path/to/old /path/to/new /path/to/input
rc /path/to/new/bench/m31-grid/eqpair/measure.rc >trials
```

Run `python3 audit.py trials` on a host with Python. The raw columns are block, interval, arm, elapsed nanoseconds, reductions, collections and answer. [Recorded trials](limb.trials) · [Earlier source-level experiment](../platform-control/README.md)

The full ordinary suite passed on limb. The full frontend suite and the tagged-result fixture passed with forced inline GC and forced offloaded GC. With four schedulers, the fixture ran from source and saved bytecode. The executor regression checks quanta 1–10 and equality work ceilings 1–3 against traced single-step dispatch and verifies that the fused path avoids allocating the three-word pair. The verifier regressions cover a bad tag constant, a boxed literal and an uninitialized register.

The extra full inline-GC stress run was stopped in Rhythmic Factory part two after more than six CPU minutes on that puzzle. The full offload-stress aggregate was not run.
