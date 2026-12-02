# Per-candidate costs with a parity predicate

The register-call parity fixture on arm64 limb took **20.273 ms** to count 249,999 candidates from 2 through 250,000. Native Erlang/OTP 29 JIT on the Mac took **1.463 ms**. Both ran on one scheduler and returned 124,999. All 1,176 guest invocations, including warmups, recorded zero collections.

## Accounting for the 18.810 ms gap

| Contribution | Milliseconds per count | Share |
|---|---:|---:|
| Boundaries between the fast and general interpreters, including instructions that subsequently run in general dispatch | 10.799 | 57.4% |
| Loads of the callee constants one and zero | 2.043 | 10.9% |
| Loading the starting divisor two each iteration | 0.497 | 2.6% |
| Two register moves to stage the arguments | 0.584 | 3.1% |
| Register-call frame and return, above the native local-call cost | 2.413 | 12.8% |
| Outer loop, incrementing both candidate and accumulator | 1.975 | 10.5% |
| Extra cost of computing and adding parity above that outer loop | 0.498 | 2.6% |

The components sum to the difference between the two called-program medians. The four rows for boundaries, loads and moves use all 16 combinations in the same-frame guest body. For each factor the estimate averages its marginal effect over all 24 possible removal orders. This distributes interactions such as a load being more expensive in general dispatch. The estimates depend on this fixture and these controls. The callee constants are dead in parity but live in the actual prime search.

The frame estimate subtracts the native called-to-inline difference (1.463 − 0.483 ms) from the Nervous called-to-same-frame difference (20.273 − 16.880 ms). The same-frame baseline preserves both original dispatch points and the argument staging. The stripped inline parity loop took 2.957 ms on limb and 0.483 ms on the Mac. Replacing parity with an increment of the accumulator gave 2.398 and 0.423 ms respectively. This last control still executes the bound check, next candidate, accumulator update and backedge for every candidate. The 0.498 ms difference of differences includes the remainder and the changed accumulation operand. [Arm medians, matched differences and bootstrap intervals](analysis.txt)

## Dispatch cross-check

Four arms kept all staging and loads. Each contained a marker at the original call and return sites. A bytecode `nop` transfers execution out of `smallrun` if execution reaches it there. A register self-move can run in either interpreter. Every arm recorded exactly 3,499,996 reductions and 3,500 scheduler dispatches.

| Entry / return marker | Median ms | General-interpreter instructions | Remainders in general dispatch |
|---|---:|---:|---:|
| nop / nop | 16.880 | 2,004,503 | 249,999 |
| nop / move | 17.403 | 2,004,503 | 249,999 |
| move / nop | 10.919 | 1,012,510 | 2,500 |
| move / move | 5.328 | 24,514 | 2,500 |

Replacing both markers with self-moves saved a median **11.611 ms** within pairs and won 48/48. This measures the transition together with the instructions that then execute in general dispatch. Once the entry marker has forced a transfer, the return marker can already be running in the general interpreter. The two sites therefore have different and overlapping costs. The real called program had exactly the same general-instruction and general-remainder counts as the two-nop control. All instruction counts came from separate untimed executions. [Raw coverage](coverage)

## Actual-call cross-check

With a real `callregs` still present, dropping the two dead callee loads saved 3.642 ms per matched pair. Arranging the candidate and divisor adjacently in the caller and using them directly saved another 0.622 ms, and hoisting the divisor saved another 0.403 ms. This last called variant took 15.540 ms in total. The adjacency variant relocates the upper bound once on entry and retains one extra register across the backedge. It tests a viable register layout for this known fixture. Its bytecode still checks and unpacks ordinary function entry correctly.

## Repeat the measurements

1. In the limb working tree, build the arm64 objects with `mk tests` and compile `./nervous -L lib -c examples/prime_pool.nv` into a scratch file named `stock.nvb`.
2. In host scratch, run `python3 prepare.py` alongside that saved file. The generator checks its SHA-1. It also verifies that the called and two-boundary controls are byte-identical to the preceding attribution experiment. Transfer the generated arm files, `orders`, `measure.rc` and `count.rc` to an empty scratch directory on limb.
3. There run `rc measure.rc /absolute/path/to/built/tree`, then `rc count.rc /absolute/path/to/built/tree`. The timed CLI links the production runtime objects and brackets only `nvmachinerun` with `nsec()`. The second CLI counts instructions in its own scratch copy of the executor. The timing series checks bytecode round trips, empty and short bounds with a nonzero initial accumulator, expected answers, GC counts and absence of a specialized counted block for `count`.
4. On the Mac, run `erlc parity_profile.erl` and then `erl +S 1:1 -noshell -pa . -s parity_profile run -s init stop >otp.log`. Assembly from `erlc -S parity_profile.erl` retained the call to `parity/2` and showed the literal divisor two in both parity bodies. Native trials run separately from guest timing.
5. Run `python3 audit.py` alongside the two timing logs and `orders`. Two sets of 24 guest blocks balance position and preceding arm. All warmups are discarded. Native arms run in all six orders eight times. Bootstrap intervals resample whole blocks, independently per machine.

The four digits in each factorial arm name indicate argument staging, the two entry loads, divisor reload, and the two dispatch boundaries, in that order. One enables the work. Hoisting two retains an extra register and swaps where the divisor and next candidate live. All factorial arms have the same declared register count. Guest trial columns are block, arm, nanoseconds, scheduler dispatches, reductions, collections and answer. Native trial columns are block, arm, microseconds and answer. Coverage columns are arm, general instructions, fast-interpreter entries, reductions handled in the fast interpreter, general remainder instructions and general constant loads. [Guest trials](trials) · [Native trials](otp.log) · [Audit script](audit.py)
