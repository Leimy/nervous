# Nervous handoff

M31 shipped flat storage for grids read from input and both parts of Foggy Forest. The same traversal and answers ran faster on limb and zombie. [M31 acceptance](milestones/31-grid-collections.md) · [Grid benchmarks](bench/m31-grid/README.md)

The default executor resumes fast dispatch after register calls and non-root returns, including batched execution at verified divisor-loop backedges. To validate executor changes, run the aggregate suite in ordinary, forced inline GC and forced offloaded GC modes. [Regression coverage](tests/README.md#frame-re-entry) · [Two-host acceptance](bench/runs/register-calls/reentry/default-validation.txt)

On arm64 limb, `count` now passes arguments to `prime` in registers. Prime-count through 250,000 fell from 58.48 to 49.82 ms and from 11,904 collections to zero. The change closed 28% of the gap with native Erlang at 27.93 ms. [Matched measurements and validation](bench/runs/register-calls/README.md)

Verified early-exit loops are enabled. On limb, prime-count through 250,000 took 59.41 ms and a bounded square-threshold search took 12.59 ms. The disabled-path medians were 157.68 ms and 96.76 ms with identical bytecode and scheduler accounting. [Measurements and regression coverage](bench/runs/early-exit/README.md)

With zero hoisted, the divisor search accounted for about 127 ms of a 156 ms prime count on limb. A budgeted C-local loop control took 60 ms on the same bytecode with identical scheduler accounting. [Attribution, native Erlang comparison and JIT criteria](bench/runs/prime-counted-loops/post-hoist-profile/README.md)

The actor-backed line reader and the puzzle examples available at that checkpoint passed the aggregate regression suite on limb (arm64) and zombie (amd64). Dusty Shed and both parts of Fulminating Farmland run from source and saved bytecode. The amd64 checkpoint also exercised the 16 KiB buffered line from saved bytecode under forced GC. [Puzzle commands](examples/README.md#puzzle-input-and-collections)

Both published Perilous Pier samples passed the puzzle suite on limb (arm64) from source and saved bytecode. [Day 4 commands](examples/README.md#2026-day-4--perilous-pier)

The compiler retains immediate integer literals used in equality conditions on a recursive loop path. The prime-count median fell from 185 to 169 ms on limb and from 410 to 370 ms on zombie. Native Erlang on the Mac took 27.13 ms in the same measurement session. [Paired timings, variability and reproduction](bench/runs/prime-counted-loops/condition-constants/README.md)

Advent of Code 2026 Day 1 (Dusty Shed) passed both sample parts on limb from source and saved bytecode, returning `${186276, 193050}`. The solution uses buffered lines, signed decimal parsing, and an immutable integer-keyed map. [Run Day 1](examples/README.md#2026-day-1--dusty-shed) · [Collection APIs](docs/collections.md)

Puzzle support on limb includes streaming lines, signed decimal parsing and an immutable integer-keyed map. The Sonar Sweep sample runs from source and saved bytecode in the aggregate regression suite. [Run the example and use the helpers](examples/README.md#puzzle-input-and-collections)

Direct equality branching is enabled on limb. Counting primes through 250,000 took 175.5 ms, compared with 521 ms before and 177 ms for the matched ordering-branch control. [Acceptance and raw measurements](bench/runs/prime-counted-loops/equality-branch/README.md)

Verified counted integer loops now execute by default. The seven-million-iteration squared-residue workload improved 14.7× on limb and 7.3× on zombie. [Counted-loop measurements and reproduction](bench/runs/counted-loops/README.md)

The working tree on limb is `/usr/dave/work/nervous`. M30 delivered the interactive actor shell. The subsequent finite binary64 change passed the aggregate suite on limb (arm64) and zombie (amd64). The dedicated float fixture also ran with GC stress at one and four schedulers. [Milestone ledger](STATUS.md#milestone-ledger) · [Numeric contract](docs/semantics.md#floating-point)

From the project root, run `mk tests && rc tests/run.rc` for the aggregate, or `mk nervous && rc tests/process/float.rc` for the focused numeric regression. For the full three-mode checkpoint use `rc tests/checkpoint.rc`. Queued builds on zombie use the revision submitted to the queue. [Test guide](tests/README.md) · [Worker setup](milestones/29-build-queue.md)

The earlier backedge optimization took the 7c-built integer benchmark from 67 to 12 ms on limb. The same arithmetic in native Erlang took 1.561 ms. The VM keeps its instruction pointer local across nonallocating loop operations. The compiler also removes a redundant tail-argument move when the previous value is dead. [Timings, native C and GCC controls](bench/runs/integer-dispatch/README.md)

Direct numeric ordering branches took the short arithmetic benchmark to 11 ms. Hoisting the loop constants in saved bytecode then reduced the long run from 118 to 93.5 ms. The compiler now hoists immediate integers for eligible single-clause self-tail loops. Its long run took 95 ms. [Compiler results](bench/runs/constant-hoist/compiler.md) [Constant-hoist experiment](bench/runs/constant-hoist/README.md) · [Ordering-branch results](bench/runs/ordering-branches/README.md)

On limb, slow burst workers usually waited for a signalled scheduler to get CPU time. A scratch policy let the running sender take a newly woken actor after a long idle period. At four schedulers this reduced 40,000-hop burst p95 from 3.46 ms to 28 µs and improved paired active throughput by 16.2%. An initial 5.0% throughput loss on continuous rings did not reproduce in 60 new pairs (−0.4%, interval −3.3% to +2.1%). The eligibility checks led to only nine transfers in 8.8 million steady sends. On the four-scheduler journaled counter at 150 requests/s, end-to-end p95 changed by −0.09 ms and p99 by −0.63 ms. At 450 requests/s, p99 changed from 13.46 to 13.70 ms with assistance enabled, with a wide paired interval and 12 of 24 pairs improving. [Local counter comparison](bench/runs/wake-steal/counter/README.md) [Steady-ring controls](bench/runs/wake-steal/steady-controls/README.md) [Wake-stealing experiment](bench/runs/wake-steal/README.md) · [Owner and guest kernel trace](bench/runs/owner-wake/README.md)

The TCP frame-expiry failure in the M23 checkpoint is historical. The later probe kept the original deadline and verified the expected worker count on both machines. [M23 observation](milestones/23-configurable-pool.md#verification) · [M29 follow-up](milestones/29-build-queue.md#whole-frame-expiry-follow-up-2026-11-28)
