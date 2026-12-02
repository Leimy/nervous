# Prime counting with counted loops enabled and disabled

Limb and native arm64 Erlang/OTP 29 JIT on the same Mac each counted the 22,044 primes from 2 through 250,000 by trial division. The compute measurement calls the existing prime_pool.nv count function directly. The pool measurement runs its unmodified worker and coordinator on limb, one scheduler per VM, using one worker, a persistent local TCP connection and 50 chunks of up to 5,000 candidates. Each coordinator result and worker chunk count was checked. Both guest VMs inherit the same counted-loop setting.

The Mac compute comparison uses the same starting divisor, unit increment, stopping predicate, and recursive count. The Mac TCP comparison runs separate coordinator and worker BEAM VMs with one scheduler each, the same request/reply frames and chunk ranges, one outstanding request, and a compute actor. The Erlang fixture implements the successful request path only. Nervous includes its normal monitoring, deadlines, and I/O actors. The pool timings include connecting, computing all ranges, and completing the coordinator request. Worker startup is outside both measurements; program compilation and VM launch are outside the measured execution windows.

| Median elapsed time | limb disabled | limb enabled | Mac OTP |
|---|---:|---:|---:|
| Direct count | 528.5 ms | 533.0 ms | 27.946 ms |
| One-worker TCP pool | 544.5 ms | 542.5 ms | 33.930 ms |

Each guest measurement used 12 build-identical, alternating-order pairs after one excluded warmup pair. Each Mac measurement used one warmup and 12 timed observations. The median within-pair change with counted loops enabled was +3.5 ms for compute (4 wins, 1 tie) and -4 ms for the pool (8 wins, 1 tie).

The production verifier reported zero eligible functions out of 74, including the imports. count calls prime inside the loop; prime tests a square against the limit and branches on divisibility. Neither matches the two accepted accumulation shapes. Each guest compute run recorded 103,770,854 reductions, 109,734 dispatches and 11,904 GC cycles. The bytecode builds an argument tuple before every call to prime. These are candidates for investigation; the run did not measure the time attributable to each.

## Reproduction

On limb run series.rc in an empty scratch directory. It uses the project at /usr/dave/work/nervous. To inspect the verified module, compile eligibility.c with the project's include path and link against bcread, bytecode and verify. Feed prime.nvb to its standard input. On the Mac compile prime_bench.erl with erlc. Run erl +S 1:1 -noshell -s prime_bench run -s init stop for direct compute, and python3 pool.py for the local pool. report.py reads trials, otp.log and otp-pool.log in the current directory.
