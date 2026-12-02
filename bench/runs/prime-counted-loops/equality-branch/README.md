# Direct equality branches on limb

The prime fixture counts 22,044 primes in the inclusive range 2 through 250,000 by trial division. The compiler emits a single testeq for the divisor condition in prime. Comparisons of two immediate integers can stay in the backedge interpreter. Each such comparison charges one node visit, including on a mismatch. Structural terms, floats, boxed integers and mixed-type equality retain the existing general comparison and traversal limits. Saved modules can continue to use the existing testeq opcode.

## Direct computation

Each row gives the median elapsed time for the direct count entry in 20 matched five-way blocks, one scheduler, normal GC, after one discarded warmup. The order rotates and reverses within each ten-block cycle. The runs use the CLI wall statistic, which truncates to milliseconds. Every timed invocation checked the result.

| Runtime | Saved module | Median |
|---|---|---:|
| Previous | Previous compiler | 521 ms |
| Previous | Updated compiler | 397.5 ms |
| Updated | Previous compiler | 447.5 ms |
| Updated | Updated compiler | 175.5 ms |
| Previous | Hand-edited zero-ordering control | 177 ms |

The integrated change won all 20 paired comparisons against the previous build. It saved a median of 346.5 ms within pairs. The previous 181 ms control was rerun here with the same candidate range and opcode transformation. Across pairs the new code finished a median of 1.5 ms earlier than this control. The separate compiler and runtime gains are not additive. Their combination keeps subsequent bytecodes inside the tight interpreter after the direct test.

## Native Erlang and the TCP example

Native arm64 Erlang/OTP 29 JIT on the same Mac took 29.469 ms for the direct count with one online scheduler after warmup (12 measured observations). The integrated guest took 5.96 times as long; the previous guest took 17.68 times as long. In the separately repeated one-worker TCP series the baseline and integrated Nervous medians were 533.5 and 180.5 ms, compared with 33.378 ms for native OTP, a remaining factor of 5.41. The direct compute warm controls interleaved within that second series took 516.5 and 172 ms.

## Regression and reproduction

The aggregate ran on the integrated arm64 build in normal, inline-GC stress and offloaded GC stress modes. The frontend suite runs source and saved modules. It checks direct branch emission, operand evaluation order, boxed and structured terms, signed zero, and integer versus float equality. The resumable executor test compares immediate equality with the general executor after every yield at quanta 1 through 24, checking PC, reductions and outstanding traversal visits.

Build the preceding compiler/runtime and the updated compiler/runtime in scratch trees on limb. Name the preceding executable baseline and the updated executable nervous in the integrated scratch tree. Run each with -L lib -c examples/prime_pool.nv to produce full.nvb and new.nvb, respectively. order.nvb is the baseline zero-ordering control from the sibling divisor-cost experiment. The compressed module archive contains all three measured modules. Run rc accept.rc with orders.rc and pool.rc in the scratch root. Use empty result files before repeating a series. The local TCP comparison times one worker and a coordinator with one scheduler apiece, a persistent connection and 50 chunks of up to 5,000 candidates. Each run checks the count, completed chunk count and worker exit. VM startup is outside the timed window. The matched Erlang fixture in the parent directory implements the successful TCP request path.

The final pool series was run on its own after the regression suite, replacing the earlier pool capture that overlapped a working-tree rebuild. The native JIT comparisons ran separately on the Mac. To audit the raw results, decompress timings.gz and trials.gz to timings and trials alongside the two OTP logs and audit.py, then run python3 audit.py. validation.tgz contains the regression logs and executable and module hashes.
