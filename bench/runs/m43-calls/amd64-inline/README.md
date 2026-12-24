# Inlining loop callbacks on zombie

On 9front/amd64, the [loop compiler](../../../../lib/loopjit.c) now emits
the operations of a verified leaf directly in its caller. No AMD64 opcode
or calling convention changed. `nvjitcanlink()` still returns zero, so
generated code on this backend cannot call another compiled block.
The [previous measurements](../amd64/README.md) cover the register
interpreter before this change.

## Results

[All 480 samples](calls.tsv) use the same saved [library program](../../../library.nv)
and one scheduler. Each time is the median of 12 runs in milliseconds.
The first column of timings uses the previous JIT at `3b9663352f80`.
The next two columns use the same new executable with
`nervous_callbackjit=0` and `nervous_callbackjit=1`. Speedup divides the
disabled median by the enabled median. Wins count strictly faster
enabled trials within the same pair.

| Workload | Previous JIT | Disabled | Enabled | Speedup | Wins |
|---|---:|---:|---:|---:|---:|
| Handwritten list loop | 53.5 | 54 | 55 | 0.98x | 4/12 |
| Direct helper | 851 | 849.5 | 55 | 15.45x | 12/12 |
| Named fold | 1,454 | 1,473.5 | 64 | 23.02x | 12/12 |
| Capturing fold | 1,533 | 1,528 | 67 | 22.81x | 12/12 |
| Map iterator | 457 | 461.5 | 455.5 | 1.01x | 6/12 |
| Map fold | 401.5 | 401 | 401 | 1.00x | 6/12 |
| Explicit line loop | 111 | 110.5 | 111 | 1.00x | 5/12 |
| Line fold | 139 | 136.5 | 139.5 | 0.98x | 5/12 |

The list workloads visit 4,096 elements 2,048 times. The named and
capturing callbacks compute the same multiply and add as the direct
helper and handwritten loop. All four return 51,552,190,464.

With the same binary, the named and capturing folds sped up by
23.0x and 22.8x. The corresponding gains against the
previous JIT build were 22.7x and 22.9x.
The direct helper also uses the shared leaf compiler. The callback
medians were 9 and 12 ms above the handwritten loop.
The complete folds took 7.63 and 7.99 ns per element including setup.

The map fold stayed at 401 ms. The line fold went from 136.5 to 139.5 ms
and the handwritten list loop from 54 to 55 ms. Those cases executed the
same amount of native work with either setting. The samples do not
establish a general speedup outside the three eligible loops.

## Accounting

| Workload | Total reductions | Native reductions, off | Native reductions, on | Collections, off | Collections, on |
|---|---:|---:|---:|---:|---:|
| Handwritten list loop | 92,330,530 | 91,326,992 | 91,326,992 | 5 | 5 |
| Direct helper | 134,273,570 | 32,727 | 134,252,231 | 5 | 5 |
| Named fold | 159,468,069 | 32,727 | 159,418,418 | 9 | 5 |
| Capturing fold | 159,468,074 | 32,727 | 159,418,418 | 11 | 5 |
| Map iterator | 44,077,602 | 32,727 | 32,727 | 230 | 230 |
| Map fold | 33,590,818 | 32,727 | 32,727 | 31 | 31 |
| Explicit line loop | 6,820,887 | 785,826 | 785,826 | 1,157 | 1,157 |
| Line fold | 8,000,558 | 786,078 | 786,078 | 1,281 | 1,281 |

Every mode agreed on answers and total reductions. Native counts include
input construction. The two folds each published one guarded callback
site when enabled. The direct helper uses a verified fixed target and
increments only the loop statistics. All three executed over 99.9% of
their reductions in generated code. The map and line cases did not
publish a callback site. Their native reduction counts stayed unchanged.

## Checks

The ordinary and JIT-enabled suites passed 555 checks each on both
zombie and limb. `mk jit-check` passed 134 checks on AMD64 and 150 on
ARM64. The [callback tests](../../../../tests/jit/callbacks.rc) compare the
interpreter with both settings of the JIT. They exercise a competing
actor, changed captures and targets, moving collection, forced
fallback, integer overflow and a two-scheduler run.

In a separate diagnostic build, the AMD64 emitter recorded the
expression registers that needed private stack slots. For the
[`wide` case](../../../../tests/jit/callbacks.nv) both the read and write
masks were `0xfc00` for the inlined loop, covering all six slots
(R10 through R15). Both settings charged 221,867 reductions. The
timed executable had no diagnostic instrumentation.

## Reproduce

Build `mk jit` at `3b9663352f80` in a separate directory. Run the
[matched driver](../run.rc) from the updated tree on 9front/amd64.

```rc
mk tests
mk jit-check
rc tests/run.rc
rc bench/runs/m43-calls/run.rc ../old >calls.tsv
```

The driver verifies that both compilers produce identical saved input
and reverses workload and mode order on alternate trials. Limb and
zombie also generated identical bytecode. The TSV modes `old` and
`regs` are interpreter controls. Their binaries matched after stripping
debug information. The timing columns above correspond to `oldjit`,
`regsjit` and `native`. Wall time includes building inputs, JIT warmup
and collection. Source compilation and process launch are excluded.
