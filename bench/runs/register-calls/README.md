# Passing prime's arguments in registers

Counting primes from 2 through 250,000 on limb fell from **58.48 ms to 49.82 ms**. Both builds returned 22,044. Native Erlang on the Mac took **27.93 ms**. Register calls closed **28.3%** of the previous build's elapsed-time gap with Erlang, leaving 21.89 ms. The workload uses one scheduler and the same trial-division algorithm in both languages.

| Build and saved module | Median ms | Scheduler dispatches | Reductions | GC collections |
|---|---:|---:|---:|---:|
| Previous Nervous, tuple call | 58.479 | 80,215 | 74,238,491 | 11,904 |
| Updated Nervous, same tuple module | 60.152 | 80,215 | 74,238,491 | 11,904 |
| Updated Nervous, register call | 49.819 | 73,238 | 73,238,495 | 0 |
| Native Erlang/OTP 29 JIT | 27.927 | | | |

The register module won all 24 blocks against each control. Rebuilding the program saved 8.66 ms relative to the previous build (14.8% less elapsed time). Within the updated executable, changing only the saved module saved 10.33 ms (17.2%). The updated executor took 1.67 ms longer on the legacy module, so the within-executable saving slightly overstates the end-to-end gain over the previous build. The timing includes both tuple handling and its collection cost. It does not apportion milliseconds between them.

For each of the 249,999 candidates, `count` still evaluates and stages both arguments in order. Its `callregs 10 4 8 2` takes caller X8 and X9 into `prime`'s X1 and X2. X10 receives the result. This removes the allocation and four bytecode instructions per candidate (tuple construction, arity test, two projections). Frame setup, return and the divisor loop still execute. The 999,996-reduction difference agrees with that count.

## Reproduce

On arm64 limb, build the source trees immediately before and after this change with `mk tests`. From an empty scratch directory run `rc /path/to/measure.rc /absolute/previous /absolute/updated`. The runner compiles the same example and libraries with each compiler, links a timed CLI against each tree, and times only `nvmachinerun` with `nsec()`. Startup and module loading are outside that interval. Counted loops are on and GC runs normally inline. Block 0 warms each arm. The remaining 24 blocks exercise all six orders four times, with an answer check on every invocation. The fields in the raw file are workload, block, arm, nanoseconds, dispatches, reductions and collections. [Runner](measure.rc) · [Saved module hashes](modules.sha1) · [Raw trials](trials)

On the Mac, compile [prime_bench.erl](../prime-counted-loops/prime_bench.erl) with `erlc` and run `erl +S 1:1 -noshell -pa . -s prime_bench run -s init stop` from the directory containing the beam file. Erlang times the count with `timer:tc` in microseconds and checks 22,044 every time. Its median uses 12 samples after warmup in one VM. Nervous ran in a 9front arm64 guest, Erlang natively on macOS. The gap calculation is (58.479 − 49.819) / (58.479 − 27.927). [Native samples](erlang.txt)

## Call and GC checks

The frontend suite checks source and saved execution across 64 nested calls, live caller-frame tuples, a binary and a boxed integer. It also forces inline and offloaded collection and checks pattern and wrong-arity faults. Four malformed modules cover the register range, uninitialized input, an invalid callee prologue and a body that reads the missing tuple. [Source regression](../../../tests/frontend/register-calls.nv) · [Bytecode contract](../../../docs/bytecode.md) · [Limb validation](validation.txt)

## AMD64 verification on zombie

Zombie passed the full normal regression suite after a clean native 6c build. The register-call checks covered source and saved bytecode, forced inline and offloaded collection during nested calls, pattern and arity faults, and verifier rejection of malformed register calls. [Suite results](zombie/validation.txt)

| Same updated executor, one scheduler | Tuple median | Register median | Elapsed time saved | Faster pairs |
|---|---:|---:|---:|---:|
| Zombie (amd64) | 145.60 ms | 124.26 ms | 14.7% | 24/24 |
| Limb (arm64) | 60.15 ms | 49.82 ms | 17.2% | 24/24 |

Every invocation returned 22,044 primes through 250,000. On both machines, every tuple run reported 11,904 collections and every register run reported zero. Scheduler dispatches and reductions also matched across architectures for each module.

To repeat on zombie, build the current tree with `mk -a tests`. From an empty scratch directory run `rc /path/to/measure.rc /absolute/path/to/built/tree` using the amd64 runner below. It makes a scratch compiler with register-call emission suppressed to reproduce the tuple module, then checks both module hashes against limb. One updated amd64 executable times both saved modules with counted loops enabled and normal inline GC. Block zero is a warmup. The next 24 pairs alternate order. [AMD64 runner](zombie/measure.rc) · [Raw trials](zombie/trials) · [Module hashes](zombie/modules.sha1)

The follow-up measured the call frame, divisor search and interpreter dispatch boundaries on the current register-call build. [Prime-count attribution on limb](attribution/README.md)

The default executor now includes frame re-entry and verified backedge batching. The promotion followed matched parity and prime-count runs on limb and zombie. [Measurements](reentry/README.md) · [Default-build validation](reentry/default-validation.txt)
