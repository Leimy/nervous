# Prime-count after register calls

On limb the stock register-call module counted 22,044 primes through 250,000 in **48.92 ms**. Native Erlang/OTP 29 JIT on the Mac took **28.77 ms**. Of the **20.15 ms** gap, about **1.27 ms** was the extra cost of running the full divisor search in place of a single remainder per candidate. A separate test kept the real search and measured **3.40 ms** for the Nervous register-call frame and return path over 249,999 calls, about 14 ns per call. All 24 full-work pairs favored removing the frame.

## Matched comparisons

| Median wall time (ms) | Nervous on limb | Native Erlang |
|---|---:|---:|
| Full divisor search, ordinary call | 48.915 | 28.769 |
| Full divisor search, same Nervous frame / Erlang tail transfers | 45.610 | 28.416 |
| One parity test, ordinary call | 20.411 | 1.529 |
| One parity test, same Nervous frame / Erlang inline expression | 17.303 | 0.481 |

For the one-test workload, each candidate contributes its remainder modulo two and the sum must be 124,999. The caller still evaluates and stages the same two arguments. Nervous retains the same callee entry loads and frame size in the short-call arm. All full arms must return 22,044. Every measured guest run reported zero collections.

* **Divisor search.** With the call in place, replacing the search with one remainder saved a median of 28.52 ms per matched pair on limb and 27.25 ms on the Mac. The difference is 1.27 ms (descriptive 95% bootstrap interval 0.75–1.94 ms). This comparison includes the tests, branches, continued divisions, exits and their scheduling costs. Both parity controls still do one remainder per candidate.
* **Call and return with real work.** On limb, an inlined saved module carries the caller state across the same verified divisor loop. An ordinary-dispatch `nop` stands in for each of `callregs` and `return`. This keeps both transfers between the general interpreter and its fast loop, and removes the frame setup, argument copy and return bookkeeping. The saving was 3.40 ms per pair. Register placement and the number of dead slots cleared at the outer backedge also change. Both arms ran 73,238,495 reductions in 73,238 scheduler dispatches and batched exactly 9,347,511 continuing divisor iterations. The Erlang tail-transfer version saved 0.27 ms (15/24 wins). It carries the continuation in ordinary arguments, so this comparison measures the cost of those program shapes.
* **Time left around each candidate.** Even the short predicate with its call still shows an 18.88 ms gap between the two medians. For that predicate, removing the call saved 3.01 ms on Nervous and 1.04 ms on Erlang, an excess of 1.97 ms for the measured call path. The short same-frame gap was still 16.82 ms. It includes argument staging, loads, interpreter dispatch boundaries, the first remainder, accumulation, the outer backedge and scheduler accounting. These controls leave their individual costs unresolved. The short-predicate and real-search call savings are alternative measurements and overlap.

## Why naïve inlining changes the answer

The first straight bytecode inline actually slowed the real count by **5.76 ms** per pair. The verifier recognized the relocated search, but an independent scratch counter showed that the executor batched only **6,694,065** divisor iterations. In the stock module it batched **9,347,511**. On entering through the outer backedge, `smallrun` can follow the inner `recur` without re-entering the specialized search at its header.

Putting one ordinary-dispatch boundary immediately before the divisor loop restored coverage to **9,347,610** iterations and saved **10.40 ms** versus stock. That version also lets some entry loads and caller-continuation instructions run together in the fast interpreter. Putting boundaries at the original call and return positions restored the exact stock reduction count, dispatch count and batch coverage. Its **3.40 ms** saving is the closer estimate of the frame cost. The roughly 10 ms result measures the broader opportunity in dispatch placement. [Two-boundary trials](boundary.trials) · [Loop-entry-only trials](entry.trials) · [Straight inline trials](plain.trials) · [Independent batch counts](boundary.batch)

## Reproduction

On limb, compile the working example with `./nervous -L lib -c examples/prime_pool.nv >stock.nvb` from the project root, directing the output into scratch. Use the current built arm64 tree. The generator checks the input against the SHA-1 from the register-call benchmark. In a fresh host scratch directory with the stock module, run `python3 prepare.py` to generate the three layouts, short predicate and trial order. Return the generated files and the three rc scripts to a fresh guest scratch directory. There run `rc series.rc /absolute/path/to/built/tree`. Each process uses one scheduler, counted loops and normal inline GC. The timed frontend brackets only `nvmachinerun` with `nsec()`. The separate counter build records batch coverage outside the timing series. The original runs took the plain, entry and boundary series in that order. Nine additional sample ranges, including empty and singleton ranges and perfect squares, matched independent prime counts in all full guest arms.

On the Mac, alongside the generated `orders`, run `erlc prime_profile.erl` then `erl +S 1:1 -noshell -pa . -s prime_profile run -s init stop >otp.log`. The full-call functions use the algorithm in the existing native benchmark. Checking `erlc -S prime_profile.erl` confirmed ordinary local calls to `prime/2` and `parity/2`, tail transfers in the flat search, and an immediate divisor of two in both parity bodies. Erlang times each count with `timer:tc`.

Each series discards a four-arm warmup and then runs all 24 arm orders. Guest rows contain block, arm, nanoseconds, scheduler dispatches, reductions, collections and checked answer. Mac rows use microseconds followed by the checked answer. Run `python3 audit.py` alongside the trial files and `otp.log` for medians, paired differences and counter checks. Bootstrap intervals resample complete within-host pairs independently across the machines. They describe this session. [Fixture generator](prepare.py) · [Guest runner](series.rc) · [Native control](prime_profile.erl) · [Native trials](otp.log) · [Numerical audit](audit.py)

The parity follow-up measures staging, constant loads, interpreter transitions and the outer loop individually. [Per-candidate measurements on limb](per-candidate/README.md)
