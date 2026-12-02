# Verified counted integer loops

A verified function can carry one descriptor for an ascending counted loop. The verifier derives register roles from the comparison, accumulator update and tail recursion. Supported accumulations are the sum of indices and the sum of squared indices modulo a loop-invariant integer. The execution engine checks for a unit step and small integers at entry. It keeps the counter and accumulator in C locals and charges complete iterations against the remaining reduction budget. Residual instructions, boxing, floats, zero divisors and faults follow the existing instruction path. See [the bytecode contract](../../../docs/bytecode.md#counted-integer-loops).

## Matched measurements

Elapsed milliseconds, medians of 16 alternating-order pairs after a warmup pair, one scheduler. Both arms ran the same binary and saved modules. The control set nervous_disableloops=1. Each invocation checked the numerical answer. The benchmark driver and Python audit are alongside the raw samples. Rows with one worker reply use the elapsed nanoseconds printed per message. The independent sum, near-match and ring use the CLI's millisecond wall display.

| Workload | limb disabled | limb enabled | zombie disabled | zombie enabled |
|---|---:|---:|---:|---:|
| Square, 700,000 | 10.199 | 0.699 | 19.290 | 2.639 |
| Square, 7 million | 98.345 | 6.705 | 192.300 | 26.359 |
| Sum of indices, 7 million | 66 | 5 | 118 | 10 |
| Near-match subtraction, 700,000 | 6.5 | 7 | 12 | 12 |
| Ring, 10 nodes and 20,000 laps | 79 | 79 | 171.5 | 174.5 |

Both arithmetic shapes won all 16 pairs at each size on both machines. Dispatch and reduction counts matched within every measured pair. For the two controls the median within-pair change was zero milliseconds on each architecture. These controls constrain overhead for these fixtures at the timer resolution used.

The earlier native Mac Erlang median for the long square was 16.203 ms. The earlier exact-shape prototype took 6.385 ms on limb and 25.126 ms on zombie. These are historical references from separate runs.

## Regression and reproduction

The resumable-executor test compares the two engines at every return for quanta 1 through 32, using permuted registers. It checks the PC, frame and scratch registers, reductions, pending branch charge, result and fault, including boxed transitions, signed overflow, a zero divisor, an unsupported instruction and a non-unit step. The frontend fixture checks peer progress within one scheduler. The aggregate suite was run in normal, inline GC stress and offloaded GC stress modes on both architectures.

In a fresh scratch checkout copy measure.rc and sum.nv to the project root, build the VM with mk and run rc measure.rc >trials. Run python3 report.py trials on the host. For regressions build with mk tests and invoke rc tests/run.rc in each GC configuration.
