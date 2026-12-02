# Hoisting 1 and 7 in saved arithmetic bytecode

The compiler now applies this optimization to eligible direct self-tail loops. [Compiler benchmark and scope](compiler.md)

On limb (9front/arm64), one scheduler ran one worker computing the sum of `(i*i) % 7`. Moving two integer loads before the loop saved a median 20 ms per matched pair at seven million iterations, comparing modules with identical register assignments and backedge clearing. All samples used the same 7c-built VM.

| Iterations | Compiler output | Retain registers, reload each iteration | Hoist both loads | Paired saving from loads alone |
|---:|---:|---:|---:|---:|
| 700,000 | 11.5 ms | 11 ms | 9 ms | 2 ms |
| 7,000,000 | 118 ms | 115 ms | 93.5 ms | 20 ms |

Times in the three module columns are medians of 30 blocks. The final column is the median of the within-block differences. At seven million iterations the hoisted module took 20.8% less time than compiler output and 18.7% less than the register-matched control, by ratio of medians. Hoisting beat compiler output in all 30 pairs at both sizes. Against the register control it won 29 short pairs with one tie and all 30 long pairs. [Raw trials](trials.tsv)

## What changed

Only `work/3` differs. The compiler's `recur 4 3` retains the three loop arguments and clears the temporaries. The control puts the two constants in registers 4 and 5 and uses `recur 4 5`, preserving those registers while still executing both loads. The hoisted variant loads the same registers once after unpacking the arguments and uses `recur 6 5` to return to the comparison. Both variants keep the same frame size, arithmetic operations, operand order, moves and return path. Compare the control with the hoisted module to isolate load placement. [Compiler output](baseline.nvb) · [Register control](control.nvb) · [Hoisted module](hoisted.nvb)

Every run returned twice the iteration count and collected zero times. Hoisting removed exactly `2*N - 2` reductions. For the long case, reductions fell from 70,000,102 to 56,000,104, and scheduler dispatches from 70,003 to 56,003. The measured saving includes that scheduling effect. This experiment uses immediate integers and one hot loop. A compiler implementation should limit the first change to nonallocating constants and preserve them only on backedges where their registers are valid.

## Reproduction

Copy the three saved modules, [run.rc](run.rc), and the guest's `nervous` binary to a fresh guest directory. From there run `rc run.rc >trials`. The guest runner checks the verifier/disassembler round trip of each module before timing, checks each answer, and reports VM wall time from `-s -p 1 -X`. Block zero warms up both sizes. The 30 measured blocks use all six module orders five times each and alternate which size runs first. The guest timer reports milliseconds. The VM SHA-1 was `a56766b258f71eee72e25e2a4b0b13b7ef078f0d`. Compiling `bench/cpubound.nv` with this binary's `-c` option produced `baseline.nvb` (SHA-1 `869162f2dd9f460cb4b167cb43aa5aefcbe928bf`).
