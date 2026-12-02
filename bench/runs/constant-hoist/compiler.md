# Compiler-generated loop constants on limb

Compiling ordinary `bench/cpubound.nv` now puts the integer loads for 1 and 7 before the worker's comparison. The `recur 6 5` backedge keeps the three arguments and two constants. The generated worker and the hand-written experiment execute the same hot instructions with different temporary register numbers. The compiler also hoists the decrement constant in the example's `start` and `collect` functions.

| Iterations, one worker and one scheduler | Previous compiler output | New compiler output | Hand-hoisted module |
|---:|---:|---:|---:|
| 700,000 | 12 ms | 9 ms | 9.5 ms |
| 7,000,000 | 121.5 ms | 95 ms | 96 ms |

Each entry is the median of 30 measured blocks after warm-up. All three modules ran on the same arm64 7c-built VM. Compiled source took 21.8% less time on the long run than the previous compiler output. It won 30 of 30 long pairs. The median paired saving was 26 ms against the previous compiler and 0.5 ms against the hand-hoisted module. [Raw measurements](compiler-trials.tsv)

Every short run returned 1,400,000 and every long run returned 14,000,000. All runs collected zero times. For seven million iterations, reductions fell from 70,000,102 to 56,000,104, and scheduler dispatches from 70,003 to 56,003. A literal load still costs a reduction on entry. Hoisting eliminates its repetitions, so the scheduler also enters the actor fewer times.

## Scope and regressions

The compiler selects immediate integer literals from direct self-tail arguments in single-clause functions. All direct self-tail calls must target the declared arity. The register allocator reuses the selected literals throughout the clause and keeps them above the argument slots, outside simultaneous argument moves. Boxed integers and floats are evaluated at their original sites. Argument swaps, guards and multi-clause selection retain their usual semantics. [Bytecode contract](../../../docs/bytecode.md) · [Source and saved-module regression](../../../tests/frontend/loop-constants.nv)

A fairness fixture sends a message from inside the loop and requires a peer to reply before the worker finishes. The regression also checks both backedges of a loop, sharing of a negative constant, placement of allocating operands, and a wrong-arity call. A scratch function at the 256-register limit compiled and ran. Adding one more register produced the same source diagnostic as the previous compiler. All 32 example, bench and library source files compiled and round-tripped through the bytecode verifier with `-L lib`.

The full suite passed on arm64 limb in normal, inline-GC stress and off-process GC stress modes, and on amd64 zombie in normal mode. The working checkout on limb also rebuilt and produced the measured module byte for byte.

## Reproduction

From a fresh limb directory, copy the current `nervous` binary and the saved [baseline](baseline.nvb) and [hand-hoisted](hoisted.nvb) modules here. Compile the project's `bench/cpubound.nv` with `./nervous -c` and save stdout in `control.nvb`. Run the existing [guest runner](run.rc). The row labelled `control` in that runner corresponds to `compiled` in this report. It runs one warm-up block, rotates all six module orders equally over 30 measured blocks, alternates size order, and checks the answers. Timings come from the VM's millisecond wall clock and exclude startup and compilation. The new module's SHA-1 is `3f9d6aee0e7eab515690602f6d4abe4e389c7c30`.
