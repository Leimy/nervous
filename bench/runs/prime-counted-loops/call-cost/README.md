# Cost of calling prime on limb

The direct compute entry in examples/prime_pool.nv tested integers 2 through 250,000 on limb (9front/arm64), one scheduler, normal inline collection, counted loops enabled. There were 249,999 calls from count to prime. A separate enumeration gives 9,797,528 square-and-compare tests, 9,775,484 remainder tests, and 22,044 primes. Recursive divisor steps compile to recur in the current frame.

## Cost breakdown

The original took a median 555.178 ms. Each row below is a median within-block difference over 16 measured blocks except for the outer-only wall time. These incremental costs need not add exactly to the median total.

| Work removed | ms | Comparison |
|---|---:|---|
| Divisor search and its branches and result handling | 526.926 | Original minus constant-return prime, keeping the call, arity and argument unpacking |
| Call, frame, argument unpack and return | 11.154 | Constant-return prime minus an inline constant with the original tuple still constructed |
| Tuple construction, including resulting collections and scheduler retries | 12.483 | Inline constant with tuple minus same code retaining only the argument staging |
| Argument staging | 0.763 | Staging loads and moves minus no staging |
| Remaining outer loop | 3.144 | Median time, inline constant and no argument setup |

All 16 pairs agreed on the sign for each removal. The controls replacing the predicate with one checked 249,999 as their result. Moving a saved instruction or eliminating it can also change dispatch grouping, reduction counts and yield timing. These differences measure execution-path costs. They are not isolated per-opcode cycle counts.

## GC and full-result cross-checks

The stock scheduler's optional timers measured 3.258 ms inside 11,904 inline collections (roughly 0.27 microseconds per collection). That time is already included in the tuple-path cost. Profiling the scheduler increased median elapsed time to 581.403 ms. A separate unprofiled control pre-sized the root heap by 1,100,000 words before timing using the existing collector API and incurred zero collections while counting. Its median paired saving was -0.109 ms, with eight wins in 16 and a 95% bootstrap interval of -9.333 to +2.267 ms. The larger heap changes allocation locality as well as GC frequency.

A second series used 12 measured blocks in all six orderings, twice each. Every arm computed the real 22,044. The original took 550.851 ms, a scalar calling convention took 539.595 ms, and manual bytecode inlining took 522.641 ms. The scalar control passes the candidate as the frame argument, initializes divisor two on entry, and retains the ordinary call and unchanged divisor body. The inline control relocates the same divisor instructions into the caller frame, reuses its live constant one, and adjusts backedge register retention. Removing both tuple and call saved a median 26.908 ms within pairs (12/12 wins, bootstrap interval 14.796 to 30.602 ms). The inner-loop instructions still accounted for most of the elapsed time.

## Reproduction and evidence

The scratch frontend links the same built runtime objects as the project CLI. It times nvmachinerun with nsec and optionally enables the existing scheduler profiler or pre-sizes the root heap. Timing excludes frontend setup, module loading and pre-sizing. Each arm runs in a fresh process. The first complete block in each series is a warmup, excluded from all summaries. Unprofiled rows report zero for the disabled profile counters.

From the guest project root, compile examples/prime_pool.nv with ./nervous -L lib -c into full.nvb and copy cmd/nervous/main.c as main.orig. Put both in a fresh scratch directory on the host, run python3 prepare.py and python3 inline.py there, then copy the generated modules, probe.c and the rc scripts to a fresh scratch directory on limb. Run rc build.rc, rc run.rc and rc cross.rc there. The series append to trials and cross.trials. Run python3 report.py on the host beside the two logs to reproduce analysis.txt. The runtime source and project executable used for these measurements were unchanged.
