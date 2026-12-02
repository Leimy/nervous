# Integer literals on recursive equality branches

The direct prime count checks all candidates from 2 through 250,000 with trial division. Every measured invocation returned 22,044. The compiler now keeps a small integer literal from either side of an equality or inequality condition in a register when that condition leads to a same-arity self-tail call. The existing single-clause eligibility rules apply. In `prime(n, d)`, zero is initialized once per call and survives each recursive divisor step. The remainder, comparison, branch and integer equality semantics use the existing bytecodes.

| Machine | Previous module | New compiler output | Median paired saving | Faster pairs |
|---|---:|---:|---:|---:|
| limb, arm64 guest | 185 ms | 169 ms | 17 ms | 16/16 |
| zombie, amd64 | 410 ms | 370 ms | 41.5 ms | 9/16 |

Both modules ran on the same baseline executable on each machine. A separate one-scheduler check on limb counted 83,991,931 and 74,238,491 reductions respectively. The compiler also reuses the zero register in the divisible return arm. Zombie produced byte-for-byte identical compiler output to limb. Its new-module timings clustered around 367–370 ms and 410–454 ms, so the size of the median gain is sensitive to how often the slower runs occur.

Native Erlang/OTP 29 JIT on the Mac took 27.1295 ms with one online scheduler, counting the same range and checking the same result. The updated limb guest takes 6.23 times as long, down from 6.82 in this series. The comparison includes the platform and VM differences. The OTP fixture times the count with `timer:tc`; Nervous reports scheduled execution to millisecond precision. Each series discards one warmup. There are 16 alternating-order Nervous pairs and 12 timed Erlang counts. The Erlang run was separate from the timed limb runs. [Erlang source](../prime_bench.erl) · [Native observations in microseconds](otp.log)

## Alternatives measured

| Experiment | limb medians | zombie medians |
|---|---:|---:|
| Interpreter recognizing remainder, load zero and equality together | 184 → 176.5 ms | 410.5 → 392.5 ms |
| Remainder loop without that branch, same interpreter experiment | 84 → 87.5 ms | 199 → 203.5 ms |
| Hoist only the zero load in hand-edited prime bytecode, existing interpreter | 180.5 → 166.5 ms | 413 → 374.5 ms |

The interpreter prototype tested the instruction sequence at execution time. It preserved the saved registers, program counter, comparison visits and reduction counts against the general executor at quanta 1–32 on both architectures. Its nonmatching control computes seven million squared residues with the counted-loop accelerator disabled, forcing remainders through the interpreter. The regression on that control and the independent bytecode-only improvement led us to keep the compiler change.

## Reproduction

Build baseline Nervous and the compiler change with the guest's native toolchain. `compiler.diff` is the difference from the measured baseline. Compile `examples/prime_pool.nv` with each compiler using `-L lib -c`. The old and new modules have SHA-1 hashes `5a25b85a90d1f893c5cf4b5046d4911c5373105b` and `dbaecc86f6247a832a5f43d7b47cc521806df45b`. In a fresh directory put the baseline executable under `baseline`, the old module under `prime.nvb` and the new module under `hoist.nvb`, then run `rc hoist.rc`. The generated-module series is in the two `*-generated.trials` files. Row zero is the warmup. Times are seconds.

For the hand-edited control generate `hoist.nvb` with `awk -f hoist.awk prime.nvb` and run the same script in another fresh directory. For the interpreter experiment patch the baseline with `prototype.diff` using `patch -p1`, rebuild it as `fused` and run `rc series.rc` with both executables and the old prime module. For the nonmatching control compile `bench/cpubound.nv` to `square.nvb` and run `rc control.rc`. The optional `quantum.diff` adds the yield-by-yield test for that prototype to `tests/process/exectest.c`.

The full normal suite covers the compiler change. The frontend checks result values from source and saved bytecode, confirms the literal register is initialized before the backedge and retained across it, and exercises literal equality on the left and negative literal inequality on the right. The amd64 checkpoint also runs the puzzle suite with forced GC and checks the 16 KiB line from saved bytecode.
