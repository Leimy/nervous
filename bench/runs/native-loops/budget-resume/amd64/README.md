# Budget-limited native loops on zombie

On zombie (9front/amd64), the native Forest solve fell from **82.84 ms to 49.54 ms**, a **1.67×** paired median speedup. Its full suite, reduction oracle and single-scheduler fairness checks passed. The corresponding speedup on limb was **1.67×**. Both versions were built locally on zombie using `6c` and `6l`. [Compiler commands before](results/before-build.log) · [Compiler commands after](results/native-build.log) · [Executable types](results/executables)

| One scheduler, whole solve | Before, ms | After, ms | Paired saving, ms | Paired speedup |
|---|---:|---:|---:|---:|
| Limb, 24 pairs | 37.02 | 22.12 | 14.88 | 1.67× |
| Zombie series 1 | 82.15 | 49.61 | 32.82 | 1.66× |
| Zombie series 2 | 83.45 | 49.54 | 33.15 | 1.67× |
| Zombie combined | 82.84 | 49.54 | 32.92 | 1.67× |

Each zombie series ran a warmup and 24 alternating before/after pairs. The changed executable won 48 of 48 measured pairs. File reads, grid construction, search, and scheduler setup and teardown are inside the launcher clock. Both runs used the identical private input and saved bytecode on zombie's local filesystem. Each returned 1,242. The resulting speedup compares each machine against its own earlier native build. [First series](results/first-trials) · [Second series](results/second-trials) · [Limb timings](../README.md)

## Work and fairness

Every run charged 36,254,659 reductions. The old native build completed 831,892 pairs in generated code and interpreted 33,378. The new build completed all 865,270 in generated code. Dispatches went from 37,875 to 38,936. A separate run through the native binary bound to the ordinary launcher name checked the answer and the native iteration count before running the full suite. The stock and native suites each reached their success marker. [Stock suite](results/stock-suite.log) · [Native suite](results/native-suite.log) · [Bound launcher statistics](results/witness-stats)

The three-image build included the competing-actor fixture. A worker processed 10,000 items in 162 generated batches on one scheduler, and found the other actor's reply in its mailbox using a zero-timeout receive. Both executors charged 241,339 reductions for the fixture. The differential oracle compared interpreter and native state at 24 reduction boundaries, resumed after eight moving collections, and verified a zero-commit retry, progress with one-reduction grants and 49 forced GC requests. Checks passed from source and saved bytecode as applicable. [Fairness counters](results/nervous-native.fair-stats) · [Differential and CLI checks](results/native-check.log)

An initial stock-suite run stopped when a nested `rc` in the 9P counter-client fixture could not find its `value` helper. The unchanged fixture passed in a fresh CPU session, followed by the full stock suite. The recorded replay ran both complete suites with the benchmark's shell functions removed from the test environment. [Initial fixture diagnostic](results/initial-counter-client.log)

## Replay

On the Mac, run from a copy of `bench/runs/native-loops/budget-resume/amd64` with its parent directories and the 9vz conduit tools available.

```sh
export PATH="$HOME/srcs/9vz/vzrun:$HOME/srcs/gcc-9front/scripts:$PATH"
sh run-zombie.sh /tmp/new-forest-amd64-results radio.leimy.omg.lol
```

The runner snapshots limb's checkout, derives the matched native packs on the Mac, and builds and executes them in zombie's temporary directory. The reverse patch reconstructs the four earlier runtime and generator files in a private copy and checks their hashes. Zombie verifies the bytecode independently. The results directory must be new. Successful runs return the logs and clean both guest scratch directories. [Runner](run-zombie.sh) · [Remote commands](zombie.rc) · [Baseline patch](before.patch) · [Pack and input hashes](results/inputs)
