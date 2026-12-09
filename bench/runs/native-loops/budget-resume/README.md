# Forest on limb after yielding at the native loop header

On 9front/arm64, the integrated native build recovered **14.88 ms per solve** on Foggy Forest part two. The earlier attribution measured about 15 ms of active interpreter time in pairs that exceeded the reductions left in their slice. Each of those pairs now resumes in generated code. The paired saving is a whole-program measurement, including the cost of the extra scheduler dispatches.

| Whole solve, one scheduler | Previous native build | Resume on next slice |
|---|---:|---:|
| Median elapsed, ms | 37.022 | 22.121 |
| Middle 50% of trials, ms | 36.806–37.125 | 22.049–22.215 |
| Pair iterations in generated code | 831,892 | 865,270 |
| Pair iterations in the interpreter | 33,378 | 0 |
| Reductions | 36,254,659 | 36,254,659 |
| Scheduler dispatches | 37,875 | 38,936 |
| GC collections | 1,893 | 1,877 |
| Answer | 1,242 | 1,242 |

On December 8, 2026, 24 alternating matched pairs after warmup gave a **1.67×** speedup and **40.2%** less elapsed time. The first comparison used the previously deployed Forest/Sonar executor and a new build with the same module selection. A separate comparison rebuilt both versions with a third image for the fairness fixture and saved 14.85 ms. Each run used the same saved bytecode and input. The earlier native Mac Erlang/OTP 29 run with one scheduler took 7.82 ms, putting the current cross-environment ratio at about 2.83×. [Deployed comparison](production-trials) · [Two rebuilt binaries](rebuilt-trials)

On zombie (9front/amd64), the native Forest solve fell from **82.84 ms to 49.54 ms**, a **1.67×** paired median speedup. Its full suite, reduction oracle and single-scheduler fairness checks passed. [Amd64 verification and timings](amd64/README.md)

## Correctness

The generated loop reports the exact cost of the next iteration only on a budget exit. Registers and the traversal-work remainder describe the first uncommitted iteration. The executor yields if that iteration fits the full grant. If the grant itself is too small, ordinary bytecode dispatch makes progress. Empty-list and representation exits keep their existing behavior.

The differential test checks PCs, live registers, work remainder, reductions and moved roots against the ordinary interpreter. It covers 24 exact/adjacent boundaries, eight resumes with an intervening moving collection, a zero-commit attempt after one ordinary instruction, repeated one-reduction grants and 49 forced GC requests. On a single scheduler the worker sent a request to a second actor, verified 10,000 list elements in native batches, and found the peer's reply with a zero-timeout receive. Both source and saved bytecode passed. The full regression suite passed on limb with both the ordinary and native executors. The all-trees Forest sample also executed all 1,176 pairs in generated code. [Differential test](../../../../tests/native/oracle.c) · [CLI regression](../../../../tests/native/run.rc)

## Replay

Save the previous native binary before rebuilding. Build each version's C pack with its corresponding generator. Select Forest and Sonar for both. Then use a fresh guest output directory. The driver checks the bytecode and private input fingerprints, answer, reductions and native coverage on each run. It uses the existing launcher wall clock through its nanoseconds-per-message statistic. Multiplying by the verified 286 messages recovers elapsed time within 285 ns. [Driver](matched.rc) · [Host summary](summarize.py)

```rc
cd /usr/dave/work/nervous
./nervous -L lib -c examples/foggy_forest.nv >/tmp/forest-budget.nvb
rc bench/runs/native-loops/budget-resume/matched.rc /tmp/nervous-native-before ./nervous-native /tmp/forest-budget.nvb input /tmp/forest-budget-trials
```

Copy the resulting `trials` file to the Mac and run `python3 summarize.py trials` from this directory. The trace, reduction and pair assertions apply to input SHA1 `175c67530eaec99dc01a07505d768d4e6a7bfb01` and module SHA1 `5df05936963a12fe1839917f725ef8af495e3efc`.
