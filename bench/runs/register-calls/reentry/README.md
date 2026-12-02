# Re-entering the fast interpreter across frames

On limb, prime-count through 250,000 took **29.45 ms** with the prototype, down from **49.08 ms**. Native Erlang/OTP 29 JIT on the Mac took **29.13 ms**. The parity workload fell from **20.69 to 10.59 ms**, against **1.51 ms** for Erlang. Both guest improvements held in all 24 matched blocks and in a separate 24-pair confirmation. The combined executor is now the default. From the project root, build it and run the regression suite.

```rc
mk tests
rc tests/run.rc
```

For an isolated native build, pass a fresh absolute directory to the wrapper. Add a second argument, `baseline`, to reverse the archived change in that copy and build the earlier executor for comparison. [Historical patch](reentry.patch) · [Build wrapper](build.rc) · [Default-build validation](default-validation.txt)

## Measurements

| Workload | Previous | Frame re-entry alone | Loop batching change alone | Combined | Native Erlang | Previous gap closed |
|---|---:|---:|---:|---:|---:|---:|
| Prime-count | 49.077 ms | 61.525 ms | 48.242 ms | 29.447 ms | 29.132 ms | 98.4% |
| Parity | 20.693 ms | 10.843 ms | 20.605 ms | 10.590 ms | 1.512 ms | 52.7% |

The fraction closed is (previous − combined) / (previous − native). The second series alternated only the two end-to-end builds and used a fresh native Erlang VM. It put prime-count at 29.16 ms against Erlang’s 28.52 ms (96.9% closed) and parity at 10.59 ms against 1.49 ms (53.0% closed). These are single-scheduler elapsed times on two different systems, an arm64 9front guest and a native macOS JIT. Prime-count came within 0.32–0.63 ms in these sessions. Parity still took about seven times the native time. [Numerical audit](analysis.txt) · [Primary guest samples](trials) · [Confirmation samples](confirm.trials) · [Native samples](otp.log) · [Native confirmation](otp-confirm.log)

Frame re-entry makes a difference even when the number of reductions is identical. In the parity control, general-interpreter instructions fell from 2,004,503 to 508,508. Of 249,999 remainders, 999 reached general dispatch with the combined prototype. On prime-count, simply resuming fast dispatch after a call let the fast interpreter follow the inner backedge itself, bypassing the usual entry into the specialized divisor search. The number of divisor iterations executed in batches fell from 9,347,511 to 6,670,251 and the program slowed down. Recognizing that verified backedge inside the fast interpreter restored all 9,347,511 batched iterations while reducing general-interpreter instructions from 3,631,192 to 769,211. [Untimed coverage counts](coverage)

## GC and scheduler semantics

Register calls still check limits, reserve capacity, service collection requests and push the callee frame in the general interpreter. A non-root return stores its result and restores the caller before re-entry. Both paths reload the current function and registers from the active stack. Tracing continues through ordinary instruction dispatch. The fast interpreter stops at an unsupported instruction or a result requiring allocation. Re-entry uses the remaining quantum, and a fast recursive backedge consumes its reduction before offering the rest of the quantum to a verified loop.

The full limb suite passed in normal mode, with forced inline GC and with forced offloaded GC. The two full stress runs used a fresh copy built with the saved wrapper. Its runtime and regression sources matched the measured prototype byte-for-byte.

A C regression compares fast and traced execution at every yield and collection request for quanta 1–32. It checks active frames, register values, GC demand, reductions, equality visits, deferred branch charge, result and fault. Cases force stack growth, boxed arithmetic and moving collection. A source and saved-module test signals a peer halfway through a register-call loop and requires its reply at a zero-timeout poll on one scheduler. A separate nested-call fixture completed 327 forced collections with zero failures in each combination of inline/offloaded GC and one/four schedulers. [Suite and stress results](validation.txt)

Each benchmark result was checked on every run. Prime-count returned 22,044 in 73,238 dispatches and 73,238,495 reductions. Parity returned 124,999 in 3,500 dispatches and 3,499,996 reductions. All four builds had identical counters and zero benchmark collections. Eight additional input ranges including an empty range, singleton primes, composites and perfect squares agreed with independent counts for both builds and both workloads.

## Reproduction

1. Run `rc bench/runs/register-calls/reentry/build.rc /tmp/nervous/reentry-old baseline` and `rc bench/runs/register-calls/reentry/build.rc /tmp/nervous/reentry-current` from the project root. In an empty scratch directory copy the old and current trees’ `src/lib/exec.c` to `before.c` and `after.c` respectively. Run `python3 prepare.py` there on a host with Python to generate the two partial controls and balanced trial order.
2. Compile the existing example with `./nervous -L lib -c examples/prime_pool.nv` from the project root, redirecting output to a scratch file named `stock.nvb`. Run the [parity fixture generator](../attribution/per-candidate/prepare.py) on a host copy in its own directory. Take `stock.nvb` as `prime.nvb` and `called.nvb` as `parity.nvb`. The runner checks both published hashes.
3. In a new guest scratch directory with those two modules, the four executor sources, the trial order and the rc scripts, run `rc measure.rc /absolute/path/to/prototype/src`. All four executables use identical runtime objects and a common timing frontend apart from the executor object. Timing brackets `nvmachinerun` with `nsec()`. The series discards a warmup and uses all 24 arm orders for each workload. Run `rc coverage.rc /absolute/path/to/prototype/src` separately for instruction counts and `rc confirm.rc` for the two-build series. The coverage columns are workload, build, general instructions, general remainders, fast entries, calls reaching the divisor-batch counter and batched iterations.
4. On the Mac compile `frame_bench.erl` and run `erl +S 1:1 -noshell -pa . -s frame_bench run -s init stop` once per series, writing `otp.log` and `otp-confirm.log`. Both Erlang workloads retain an ordinary local call from the counting loop. Each native run discards block zero and alternates workload order over 24 blocks.
5. Run `python3 audit.py` with both guest and native logs and the trial order. Times are medians, and the descriptive intervals for the gap fraction resample complete guest blocks and native samples independently. [Guest runner](measure.rc) · [Native benchmark](frame_bench.erl) · [Audit](audit.py)

Zombie passed the full amd64 suite in all three GC modes. The combined prototype sped up parity by 1.65× and prime-count by 1.55×. [AMD64 verification and raw trials](zombie/README.md)
