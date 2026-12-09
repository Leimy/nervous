# Integrated native loops on zombie and the Erlang comparison

On December 8, 2026, zombie built the integrated checkout with 6c and 6l and passed the full suite and native-loop checks. Against its own stock executor, the native build ran **6.5× faster on whole Forest** and **about 14× faster on Sonar**. The earlier amd64 research build measured 6.28× and 14.67× on these two workloads. The production launcher also times scheduler setup and reports whole milliseconds. [Native build log](zombie/native-build.log) · [Full suite](zombie/suite.log) · [Focused tests](zombie/native-check.log)

| Workload | Zombie stock | Zombie native | Native wins | Median paired speedup | Limb native | Mac Erlang JIT |
|---|---:|---:|---:|---:|---:|---:|
| Forest, input through answer | 530 ms | 82 ms | 24/24 | 6.51× | 37 ms | 7.896 ms |
| Sonar, construct list and score it 1,024 times | 293.5 ms | 20 ms | 24/24 | 14.63× | 8 ms | 5.570 ms |

The times are medians. The speedups are medians of within-round ratios. Each Nervous host ran two series of 12 measured pairs per workload at one scheduler, rotating both program and executor order. Round zero warmed each arm and was excluded. The launcher truncates time to whole milliseconds. Accounting for that truncation gives 6.43–6.53× for Forest and 13.93–14.68× for Sonar on zombie. [Zombie timings and work counts](zombie/summary.txt) · [Fresh limb control](limb/summary.txt)

## Gap to Erlang

Zombie's native build took **about 10.4× Erlang's time for Forest** and **3.6–3.8× for Sonar**. Zombie is a separate amd64 machine. Erlang ran natively on the Apple M5 Mac using OTP 29, ERTS 17.1.1, JIT enabled and one scheduler (`+S 1:1`).

On the **same physical M5**, Nervous in the limb VM took **4.7–4.8× Erlang's time for Forest** and **1.4–1.6× for Sonar**. Stock Nervous on limb took about 31× and 22× Erlang's time respectively. These ranges reflect Nervous's timer resolution. The same-Mac comparison still includes 9front virtualization, runtime and OS differences. [Erlang machine](erlang/erlang-machine.txt) · [Series one](erlang/erlang-first.trials) · [Series two](erlang/erlang-second.trials)

The Forest timer covers reading the same already-open input, building the grid and searching it. Both implementations found 1,242 squares. The separate Erlang prepared-grid control measured 7.843 ms and is excluded from the table. Sonar builds a 512-element list and scans it 1,024 times, returning 262,144 and 264,192. A separate untimed check counted the reference traversal. Nervous timing begins before scheduler setup and ends after actor execution and scheduler teardown. Erlang timing runs from spawning a fresh monitored worker through its exit in a warmed BEAM. Both exclude executable startup, compilation and module loading. [Erlang work check](erlang/erlang-verify.txt) · [Benchmark driver](erlang/compare_ref.erl)

## What was verified

- Limb generated canonical bytecode from the staged checkout. Its Python compiler on the Mac generated the C registries. Zombie independently rebuilt all three bytecode images, compared their contents, and used its own 6c and 6l to build the executables. [Input hashes](zombie/inputs.sha1) · [Module hashes](zombie/modules.sha1) · [Executable types](zombie/executables.txt)
- The focused build included the competing-actor fixture. It passed source and saved-bytecode checks, stale-helper fallback, GC and resource-limit fallback, single-scheduler fairness, and 24 reduction-budget boundaries with moving roots and 49 forced collector requests. Zombie then rebuilt with only Forest and Sonar selected. That executable passed the focused two-image checks and the full ordinary suite through a private bind to the normal launcher name. A Sonar run through that name reported 500,079 native iterations. [Two-image checks](zombie/two-image-check.log) · [Bound launcher statistics](zombie/bound-stats)
- Every timing trial checked the result. Forest charged 36,254,659 reductions and Sonar 21,460,514 in both arms on both hosts. The native executor completed 831,892 Forest iterations and 500,079 Sonar iterations per trial.

## Replay

With these files on the Mac, the 9front conduit tools on PATH, and authenticated CPU access from limb to zombie:

```sh
sh run-zombie.sh /tmp/new-zombie-loop-results
sh erlang/run-erlang.sh /path/to/forest-input /tmp/new-erlang-loop-results
```

The first command snapshots `/usr/dave/work/nervous` on limb and uses private local storage on zombie for building and timing. It accepts an optional hostname as the second argument. The second command verifies the input hash, builds the Erlang references and collects times and answers. To audit the saved Nervous rows independently, run `python3 audit-native.py zombie` or `python3 audit-native.py limb` from this directory.
