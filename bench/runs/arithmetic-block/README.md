# Specialized integer block on limb

This experiment tests the cost of interpreting the continuing arm of the sum-of-squared-residues loop in bench/cpubound.nv. The runtime patch lives here as a prototype. It recognizes the verified instruction sequence and its register operands, and checks the actual tagged constants 1 and 7. The source compiler and saved bytecode are identical across runs.

| Iterations | Stock 7c VM | Specialized 7c VM | Native Mac OTP JIT | Stock / specialized |
|---:|---:|---:|---:|---:|
| 700,000 | 8.839 ms | 0.663 ms | 1.628 ms | 13.34× |
| 7,000,000 | 90.911 ms | 6.385 ms | 16.203 ms | 14.24× |

Both guest builds ran one scheduler on limb. Each size had one discarded warmup pair and 24 measured pairs in alternating build order. Each trial spawned one worker, received one reply, and checked the answer. The CLI divides elapsed nanoseconds by messages sent when printing ns per message. With exactly one send this retains the full elapsed time, including spawn and reply, and avoids the truncated millisecond wall display. Erlang ran separately on the same Mac with +S 1:1, one warmup block and 12 measured blocks. The earlier default-build deadline report used the same Erlang fixture. All entries above are medians.

On the longer loop this removes 84.526 ms against a 74.708 ms baseline gap to Erlang. The prototype finished 9.818 ms ahead. It won all 24 guest pairs at each size. The specialization uses a C loop with a literal divisor and bounds checked once per batch. The result includes both savings from those checks and savings from avoiding bytecode dispatch. It only describes this instruction shape.

## Execution and validation

A batch executes complete continuing iterations at eight reductions apiece (including two for the fused comparison), capped by the current remaining quantum. A bound on the index guarantees the square fits a small integer. A separate bound on the accumulator covers every addition in the batch. On exit the block restores the index, accumulator and cleared scratch registers at the loop header. The existing interpreter handles leftover reductions, boxed values, arithmetic faults, floats and the loop exit. Tracing retains the ordinary execution path.

Both builds reported 5,600,104 reductions and 5,603 dispatches for the short benchmark and 56,000,104 reductions and 56,003 dispatches for the long one. The differential fixture checks a runnable peer makes progress on a single scheduler, transitions to boxed integers in the square and accumulator, signed overflow in each, a negative index range, and a floating accumulator. It compares answers, fault reasons and reduction/dispatch counts. The raw results and full normal regression log accompany the patch.

## Reproduction

In a fresh scratch checkout on limb, clean-build nervous, copy it to baseline, apply runtime.diff with patch -p1, and rebuild nervous. Copy checks.nv and series.rc to the scratch root and run rc series.rc in an empty result set. The runner appends to trials. Build the normal tests with mk tests and run rc tests/run.rc. For the comparison on macOS, compile arithmetic.erl with erlc and pass the contents of eval.txt to erl +S 1:1 -noshell -eval. otp.tsv records microseconds.
