# Benchmarks

[Multicore ARM64 JIT](runs/m47-multicore/README.md) compares fixed fold, hash map and local client/server workloads on limb with native Erlang at one, two and four schedulers.

[M47 progress watchdog](runs/m47-qlock/README.md#optional-progress-watchdog) checks for a stalled four-scheduler run on ARM64 9front. Run `rc bench/runs/m47-qlock/capture.rc check` to verify lock ownership and stack capture against a forced stall and a slow, progressing workload.

[Bounded worker pool](runs/m44-pool/README.md) measures completed jobs per second, rejection rate, allocation high-water and separate p99 latencies for work and overload replies on limb and zombie.

Compare guarded callbacks on [limb](runs/m43-calls/README.md) and [zombie](runs/m43-calls/amd64-inline/README.md) with the [earlier AMD64 fallback](runs/m43-calls/amd64/README.md). All runs use the same M43 library program.

[Collection and line callbacks](runs/m43-library/README.md) compare direct calls, folds, a map cursor and Warehouse input on limb with one scheduler.

[Skipping exhausted JIT checks](runs/m42-probes/README.md) measures prime-count, both Forest parts, arithmetic and rings with the same saved images.

[Apple Silicon JIT](runs/m42-jit/README.md) compares the stock interpreter, the JIT binary with compilation off and on, and Erlang at one scheduler.

[Native Mac interpreter](runs/m42-darwin/README.md) compares saved bytecode on macOS and 9front with native Erlang on the same Mac.

[Grouped retirement](runs/m41-group/README.md) compares one server checkpoint with eight on the same persistent channels.

[Persistent RPC channels](runs/m41-channels/README.md) compare fresh and reusable routes at four pipeline depths over one authenticated connection.

[Independent counter writes](runs/m41-pipeline/README.md) vary concurrent calls on one SSH connection with eight fixed outboxes and one writer.

[Long-lived counter client](runs/m41-outbox/README.md) compares a single outbox actor with per-call replay across a local pipe and the authenticated LAN.

[Counter retirement over SSH](runs/m41-retirement/README.md) compares one to 32 writes per checkpoint, including the last drain and both log sizes.

Verified early-exit loops are enabled. On limb, prime-count through 250,000 took 59.41 ms and a bounded square-threshold search took 12.59 ms. The disabled-path medians were 157.68 ms and 96.76 ms with identical bytecode and scheduler accounting. [Measurements and regression coverage](runs/early-exit/README.md)

With zero hoisted, the divisor search accounted for about 127 ms of a 156 ms prime count on limb. A budgeted C-local loop control took 60 ms on the same bytecode with identical scheduler accounting. [Attribution, native Erlang comparison and JIT criteria](runs/prime-counted-loops/post-hoist-profile/README.md)

## Current performance work

[Allocating JIT loops](map-build/update-jit/README.md) compares spread-key
hashmap construction on limb and macOS with the checked interpreter and
native Erlang on the Mac.

[Checked multiplication](map-build/wide-mul/README.md) measures the
fast interpreter on spread-key hashmap builds and a narrow-operand
control, using the same saved bytecode on limb and macOS.

[M40 paired register calls](runs/m40-calls/README.md) compares short and long reports, mixed and echo services, GC and runnable peer latency against M39 on limb and [zombie](runs/m40-calls/amd64/README.md).

[M40 five-report profile](runs/m40-panel/README.md) measures warm worker time, register traffic, function transitions and the effects of collection on native execution.

[M39 native path selection](runs/m39-integrated/README.md) compares the
integrated five-entry selector with the byte-admission revision. It
covers short and long calls, peer latency, two Forest parts, run-length
encoding and the 64-actor services. AMD64 checks the frame path.
[Byte-based admission](runs/m39-admit/README.md) covers compilation
limits, the AVL reserve and [AMD64 pressure](runs/m39-admit/amd64/README.md).

[M38 irregular calls](runs/m38-irregular-child/README.md) compares child
resumption off and on through warmup on limb. It includes peer waits,
GC, 64-server workloads and a control that keeps the direct loop active.

[M38 resumable child calls](runs/m38-child/README.md) compares the
previous build, the integrated default and explicit opt-in at the
1,000-reduction boundary, with peer latency and a native Erlang reference.

[M38 shared AMD64 arena](runs/m38-arena6/README.md) compares both
Forest orders, loop and AVL publication order, and a two-site control
on zombie. The same runs on limb check the unchanged ARM64 backend.

[M38 integrated continuation](runs/m38-continuation/README.md) compares
the shared-arena build before and after direct leaf retries on limb,
checks peer latency and measures the AMD64 fallback on zombie. The
launcher-only control keeps the scheduler and JIT sources unchanged.

[M38 worker timings](runs/m38-afterbatch/README.md) compare through_fair with native Erlang on the Mac. Use the inner worker times for computation and the broader times for root creation and completion. The historical comparison mixes those scopes.

[M38 large-heap profile](runs/m38-largepath/README.md) measures generated code, transitions, interpreter work and scheduling, including sensitivity to the remaining budget at a call.

[M38 continuation prototype](runs/m38-resume/README.md) tests linked leaf calls across scheduler slices in a scratch ARM64 build at the usual 1,000 reductions.

[M38 least-squares curve](runs/m38-distance/README.md) measures native continuation with short, long and alternating calls, including replay, GC and peer scheduling.

[M38 linked call backoff](runs/m38-backoff/README.md) tests whether fallback cost predicts when to skip or limit the next native attempt.

[M38 on-demand history](runs/m38-sparse/README.md) measures the control slowdown, allocator costs and 60-worker cases on limb.

[M38 irregular calls](runs/m38-irregular/README.md) compares shuffled and grouped searches, runnable peer waits and history retention over 256 requests per worker.

[M38 repeated expensive calls](runs/m38-streak/README.md) tests consecutive misses and a running score against the same searches and peer waits.

[M38 heavy peer waits](runs/m38-tail/README.md) traces native retries, fallback, inline GC and the five available JIT segment slots on limb.

[M38 shared code arena](runs/m38-arena/README.md) compares ARM64 JIT storage with eight or nine live blocks, including warmup and steady peer latency.

[M38 mixed JIT workloads](runs/m38-mixedjit/README.md) checks AVL and loop code lifetimes, measures twelve workloads and isolates the cost of a five-block limit.

[M38 batch relocation](runs/m38-batch/README.md) compares retained lists, low survival, forced growth and local messages on limb and zombie. The same-executable controls separate the cost of relocation from changes in code placement.

On limb, compiling chained guards as branches and matching an indexed byte in one instruction reduced Foggy Forest elapsed time by 10–11% and Hill Climbing by 4%. [Matched controls and replay instructions](runs/byte-lookup/README.md)

A verified divisor search can test two consecutive indices with one remainder operation. Counting primes through one million took 124 ms on limb and 322 ms on zombie, down from 136 ms and 417 ms in the matched series. [Divisor batches, application controls and Erlang comparison](runs/divisor-pairs/README.md)

The executor resumes verified counted-loop functions in fast dispatch after a scheduler yield. On limb the two equal-work arithmetic layouts took 61.806 and 61.608 ms in the first series. Direct prime-count through 250,000 took 27.372 ms, down from 29.401 ms. [Two-host comparison and raw trials](runs/quantum-reentry/README.md)

The compiler binds a fresh tuple-pattern name in the field extraction register. Recompiling Hill Climbing removed 1,988,866 reductions and cut elapsed time by about 12% on both limb and zombie with the stock runtime. [Matched compiler measurements](runs/tuple-projection/README.md)

M31 compares read time, grid lookup time and total runtime on Foggy Forest and Hill Climbing on limb and zombie. [Grid comparison](m31-grid/README.md)

Hoisting equality-test constants reduced direct prime counting from 185 to 169 ms on limb and from 410 to 370 ms on zombie. [Current compiler comparison and native Erlang reference](runs/prime-counted-loops/condition-constants/README.md)

Direct equality branches cut limb prime counting through 250,000 from 521 to 175.5 ms. [Matched runs and Erlang comparison](runs/prime-counted-loops/equality-branch/README.md)

The verified counted-loop engine runs by default. [Matched results on limb and zombie](runs/counted-loops/README.md)

The integrated timer service reduced 450/s journaled-counter p99 by 65.5% on limb. The paired busy-actor throughput changes were −0.77% and −1.59% for 2 ms and 20 ms deadlines, with both intervals spanning zero. [Regression, paired measurements and native OTP comparison](runs/wake-steal/counter/timer-service/default/README.md)

Compiler-generated constant hoisting took the arithmetic loop from 12 to 9 ms at 700,000 iterations and from 121.5 to 95 ms at seven million on limb. [Reproduction and raw trials](runs/constant-hoist/compiler.md)

Hoisting the two immediate integer loads in saved arithmetic bytecode took the seven-million-iteration loop from 118 to 93.5 ms on limb. The register-matched control took 115 ms. [Trials and saved modules](runs/constant-hoist/README.md)

Direct numeric ordering branches reduced the one-worker loop from 12 to 11 ms for 700,000 iterations. At seven million iterations the updated VM ran the old bytecode in 122 ms and the new bytecode in 114.5 ms. The ring control had a median paired difference of zero. [Matched trials and reproduction](runs/ordering-branches/README.md)

Backedge dispatch and direct writes to a safe tail-argument slot took the one-worker integer loop from 67 to 12 ms on limb. Native Erlang took 1.561 ms on the Mac. Keeping the rest of the limb VM identical, compiling the isolated dispatch loop with GCC instead of 7c took it from 12 to 9 ms. [Method, compiler controls and raw trials](runs/integer-dispatch/README.md)

## Earlier arithmetic measurements

**Integer arithmetic.** On limb, twelve alternating pairs ran the same saved `bench/cpubound.nv` bytecode with one scheduler, one worker and 700,000 iterations. Both binaries returned 1,400,000. Median runtime rose from 67 ms before finite floats to 72 ms after (+7.5%). Two scratch shortcuts for tagged integers left a similar gap. This comparison measures an integer workload; float throughput needs its own measurement. [Fixture](cpubound.nv) · [Earlier arithmetic preflight measurements](runs/arith-preflight/limb.txt)

Before the comparison-branch change, on the same float-capable limb binary the compiler-generated loop took **72 ms** and the hand-written bytecode took **46.5 ms** (one warm-up pair, then twelve alternating pairs). Each run returned 1,400,000 with zero collections. The compiled module executed 8,400,105 reductions against 4,900,128 for the hand-written version. That compiler reloaded 1 and 7 on each iteration, tested a comparison result against both boolean atoms on the continuing path and moved two results before `recur`. The diagnostic hoists both constants, branches once and writes directly into the loop registers. Measure each change separately. Any compiler lowering must preserve argument swaps, guard and fault behavior, and preemption at reduction boundaries. [Paired guest results](runs/arith-preflight/post-float-loop.tsv) · [Diagnostic bytecode](runs/arith-preflight/register-loop.nvb)

**Branching on a comparison.** At this earlier checkpoint the compiler emitted one boolean test for an `if` whose condition was a direct comparison. General conditions retain both atom tests and the `match_fail` path. The comparison itself still executes and can fault. Recompile source to get the shorter branch. [Compiler regression](../tests/frontend/comparison-if.nv)

On limb, the pre-change interpreter ran all three saved arithmetic modules with one scheduler, one worker and 700,000 iterations. Each run returned 1,400,000 and collected zero times. After a warm-up, 24 measured blocks used all six variant orders equally. The new bytecode was faster in 23 blocks and tied once. The median paired saving was 5 ms.

| Arithmetic module | Median wall time | Reductions |
|---|---:|---:|
| Before | 71 ms | 8,400,105 |
| Single comparison branch | 66 ms | 7,700,103 |
| Hand-written register loop | 46 ms | 4,900,128 |

For a control, the same interpreter ran `examples/ring.nv main 10 20000` for 12 alternating pairs after warm-up. Both compilers emitted byte-for-byte identical ring modules. Each run returned 200,000. The medians were 81.5 and 80.5 ms, the median within-pair difference was zero, and reductions (4,240,290) and collections (24,442) were identical. The arithmetic change closes 5 ms of the 25 ms gap in this session. The new loop still loads two constants and moves two results on the continuing path. [Raw trials, including warm-ups](runs/arith-preflight/comparison-branch.tsv)

To repeat the integer case, compile once with `./nervous -c bench/cpubound.nv > /tmp/cpubound-$pid.nvb`, then run each executable with `-s -p 1 -X /tmp/cpubound-$pid.nvb main 1 700000` in the same rc session. For the compiler comparison, run the same executable and arguments with `bench/runs/arith-preflight/register-loop.nvb` as the second module. Alternate which runs first. Compare the reported wall time and check results, reductions and GC counts. A useful next experiment is to measure the add, multiply, remainder and comparison paths separately and inspect the generated arm64 instructions for the one that regresses. Call-target caching and register-based self-tail calls are already implemented. [Call timings](runs/call-targets/limb.txt) · [Self-tail timings](runs/self-tail/limb.txt)

## Actor wake latency

With four schedulers, eight rings and 40,000 hops per burst, idle admission improved active throughput by 25.7%. In the detailed trace, send-to-handler p95 rose from 3.558 to 5.411 ms. Runnable-to-dispatch wait accounted for over 98% of the time in the p94–p96 band on both builds. The follow-up traced the owner across steals and matched semaphore wakes to guest kernel events. Across 92 distinct slow wakes the scheduler was ready for a median 2.85 ms before running. Sparse controls sustained 1.10–1.11 million active hops/s at 3.28 ms p95. [Owner phases, migrations and kernel trace](runs/owner-wake/README.md) [Burst throughput](runs/idle-bursts/README.md) · [Per-delivery trace](runs/burst-worker-trace/README.md)

Letting a running sender take a newly woken actor after a long idle period reduced 40,000-hop burst p95 from 3.46 ms to 28 µs in a same-binary comparison. Median paired active throughput rose 16.2%, and all four schedulers slept during the measured quiet intervals. Continuous rings lost 5.0% throughput in the first series. A 60-pair repeat measured −0.4% (interval −3.3% to +2.1%). [Steady-ring controls and counts](runs/wake-steal/steady-controls/README.md) The alternative of letting an idle thief take the last runnable actor worsened large-burst p95. Both policies are preserved as experimental patches. On the local four-scheduler journaled counter, sender assistance changed end-to-end p95 from 11.19 to 11.09 ms and p99 from 13.67 to 13.04 ms at 150 requests/s. At 450 requests/s, p99 changed from 13.46 to 13.70 ms with assistance enabled, with a wide paired interval and 12 of 24 pairs improving. [Paired counter trials](runs/wake-steal/counter/README.md) [Results, patches and samples](runs/wake-steal/README.md)

The ring experiments also compare fixed work at one, two and four schedulers and isolate the cost of crossing scheduler ownership. [Independent rings](runs/independent-rings/README.md) · [Destination-shard sends](runs/remote-send/README.md)

## Earlier runtime experiments

A prototype with one idle scheduler acquiring the global lock set raised normal four-scheduler ring throughput by 72% on limb. [Prototype, regression and paired measurements](runs/idle-admission/README.md)

The four-scheduler idle precheck found work early in 0.0104% of observed entries. [Idle-entry timing and early-return experiment](runs/idle-precheck/README.md)

On four schedulers, idle-entry rechecks that found local work accounted for 97% of global lock wait with destination-shard sends. [Caller timings and paired trials](runs/global-lock-callers/README.md)

Destination-shard actor sends were measured with normal placement, whole rings pinned, and striped rings that force remote delivery. [Throughput, lock waits and raw trials](runs/remote-send/README.md)

The sharded same-scheduler send path raised four-scheduler throughput from 0.78 to 2.04 million hops/s with whole rings pinned and from 0.85 to 1.24 million under ordinary placement. [Matched trials and lock waits](runs/local-send/README.md)

Keeping all actors of each ring on one scheduler removed almost all cross-owner sends and recovered 8 ms at two schedulers and 3 ms at four. Lock-wait probes locate the largest cost on the global acquisition path. [Matched trials, controls and diagnostic patch](runs/ring-locks/README.md)

Eight independent token rings compare fixed-work throughput across 1, 2 and 4 schedulers on limb and native Erlang/OTP. [Measurements and fixtures](runs/independent-rings/README.md)

Direct self-tail calls on limb reduced the median for `cpubound.nv main 1 700000` from 138.5 to 68 ms. The hand-written register loop ran in 43 ms in the same session. Both register loops did zero collections. The original compiled loop did 53,846. The 10-actor, 20,000-lap ring went from 97 to 79 ms. All workloads ran with one scheduler. After a warm-up, 20 rounds alternated forward and reverse build order and checked every answer. [Raw wall times](runs/self-tail/limb.txt)

The arithmetic interpreter now reuses its checked result after heap reservation. On limb the median for `cpubound.nv main 1 700000` went from 144 to 140.5 ms (20 alternating pairs, one scheduler). A diagnostic that kept the three loop arguments in registers took 45 ms on the changed interpreter, returned 1400000, and eliminated 53,846 collections. It also hoists constants and simplifies control flow. Run it with `./nervous -s -p 1 -X bench/runs/arith-preflight/register-loop.nvb main 1 700000`. At this earlier checkpoint the compiler emitted tuple-based self-tail calls. The later register-based lowering is measured above. [Paired timings](runs/arith-preflight/limb.txt) · [Compiler counters](runs/arith-preflight/compiler.stats) · [Register-loop counters](runs/arith-preflight/register-loop.stats)

On limb (arm64), resolving call targets before execution reduced median arithmetic time from 152 to 141 ms and the 10-node, 20,000-lap ring from 101 to 98 ms. Both builds ran identical saved bytecode with one scheduler. Each workload had one warm-up pair and 20 measured pairs in alternating order. Arithmetic used `bench/cpubound.nv main 1 700000`; the ring used `examples/ring.nv main 10 2000` and `main 10 20000`. Every result was checked. [Paired scheduler wall times](runs/call-targets/limb.txt)

M23 verified three workers on the direct home LAN, including interruption of the amd64 worker after it accepted a range. The local and LAN fixtures verify every range count. [LAN evidence](runs/m23-configurable-pool/lan-proof.txt) · [Checkpoint](runs/m23-configurable-pool/summary.txt)

M22 reused one connection per worker. The direct-LAN two-worker comparison measured 1.74× speedup over M21 at 25 candidates per chunk. The clean checkpoint passed all modes, with zero count changes and 12 historical cost flags against T01. [Matched timings](runs/m22-persistent-connections/lan-summary.md) · [Checkpoint](runs/m22-persistent-connections/summary.txt)

On the direct home LAN, counting through 250,000 first benefited at 100 candidates per chunk, and reached 1.31× at 62,500. The local worker had the lower median throughout the 10,000-candidate workload. [Matched timings and audit](runs/m21-home-lan/README.md)

The M21 three-VM example counted 1,229 primes through 10,000 in 40 chunks. The clean guest checkpoint passed all regression modes and benchmark commands. The small suite recorded zero count changes and 12 cost flags against T01. The two-host café run measured up to 1.32× speedup. [Matched measurements](runs/m21-cafe-250k/README.md). [Checkpoint](runs/m21-worker-pool/summary.txt) · [Prime-count run](runs/m21-worker-pool/prime-10000.log)

The M20 checkpoint exercises TCP frame deadlines in normal, inline-stress and offload-stress modes. The small benchmark compares general runtime costs against T01. [Checkpoint summary](runs/m20-frame-deadlines/summary.txt) · [Comparison](runs/m20-frame-deadlines/small-compare.log)

The M19 checkpoint passed all three regression modes, shard smoke and the benchmark commands. The six small shapes had zero count changes and 11 cost flags against T01. [Checkpoint summary](runs/m19-driver-deadlines/summary.txt) · [Historical comparison](runs/m19-driver-deadlines/small-compare.log)

The M18 clean checkpoint passed normal, inline-stress and offload-stress suites, shard smoke and all benchmark commands. The historical T01 comparison recorded zero count changes and 12 cost flags across six small shapes. These measurements do not isolate TCP-service throughput. [M18 summary](runs/m18-tcp-service/summary.txt) · [Comparison](runs/m18-tcp-service/small-compare.log)

The M17 clean guest checkpoint passed all regression modes and benchmark commands. The six small shapes had zero count changes and 12 cost flags against T01. [M17 summary](runs/m17-driver-services/summary.txt) · [Comparison](runs/m17-driver-services/small-compare.log)

The actor-opened port checkpoint passed the build, all three regression modes, shard smoke tests and benchmark commands. Across six small shapes, comparison with T01 reported zero count changes and 12 cost flags. This comparison spans several milestones and does not isolate the cost of opening a port. [Checkpoint summary](runs/open-port-verified/summary.txt) · [Small comparison](runs/open-port-verified/small-compare.log)

M10 closeout: the [R4 record](../milestones/R4-multicore-review.md) links the accepted guest results. The matched pre/post T02 comparison did not reproduce the broad N=1 slowdown. Earlier measurements and their recommendations below describe their individual checkpoints.

Test-evidence correction (T04e): historical environment-prefixed suite passes did not prove full CLI stress, because test runners used `rfork E`. The repaired runners passed all three modes in the M10/R4 acceptance checkpoint. Existing benchmark measurements are unchanged; this correction does not turn them into stress measurements.

These measure the scheduler and message passing. They are deliberately not in `tests/run.rc`: they take seconds to minutes, and their output is numbers to compare, not pass/fail. Run them with

```text
rc bench/run.rc          # small shapes, a few seconds each
rc bench/run.rc large    # D059 motivating sizes; needs memory for 32768+ processes
```

Every run passes `-s`, so each prints `nervous` scheduler statistics to stderr: wall time, processes spawned and peak live, dispatches and reductions, messages sent and nanoseconds per message, and the heap high-water mark with a rough bytes-per-peak-process figure. Ring hops are one message each, so for the ring shapes "ns per message" is the per-hop cost.

## Shapes

- `examples/ring.nv main nodes laps` - a token circulates a ring built so it travels *downward* through process slots. Root value is `nodes * laps`, the hop count.
- `bench/ring-up.nv main nodes laps` - the same ring built to travel *upward*. Control for D059: the two must cost the same per hop. Under the pre-D059 rotating slot scan they differed by ~20x at 65535 nodes.
- `bench/waiters.nv main waiters pings` - two processes ping-pong while `waiters` others sit blocked in receive. Tests whether blocked processes cost the running ones anything. Root value is the pong count.
- `examples/sieve.nv main limit` - the process-chain prime sieve; message volume grows roughly as `limit * primes(limit)`, and every filter is a tail-recursive receive loop.

## Baseline

Measured on the D059 build (FIFO run queue), single scheduler, one virtualized core, before milestone 08 (memory). `time` output; per-hop derived.

| shape | hops | wall | per hop |
|---|---|---|---|
| ring 10 x 200000 | 2.0M | 4.2 s | 2.1 us |
| ring 1000 x 2000 | 2.0M | 4.03 s | 2.0 us |
| ring 32768 x 2000 | 65.5M | 114.75 s | 1.75 us |
| ring 65535 x 2000, **pre-D059** | 131M | 5826 s | 44 us |

`rc bench/run.rc` (small) on the same build, from `-s`:

| shape | messages | wall | ns/message | reductions/dispatch | heap/peak process |
|---|---|---|---|---|---|
| ring 10 x 200000 | 2.2M | 4.31 s | 1960 | 24 | 1504 |
| ring 1000 x 2000 | 2.0M | 3.06 s | 1525 | 24 | 1728 |
| ring-up 1000 x 2000 | 2.0M | 3.01 s | 1499 | 24 | 1558 |
| waiters 1000 x 100000 | 201k | 0.31 s | 1547 | 24 | 1445 |
| waiters 10000 x 100000 | 210k | 0.36 s | 1732 | 24 | 1238 |
| sieve 5000 | 234k | 0.42 s | 1802 | 156 | 4158 (mailbox-heavy) |

Read: ring-down and ring-up agree (D059 holds); ten times more blocked processes costs the two busy ones ~12%, which is cache, not scheduling; a ring hop is 24 reductions, so ~65 ns per reduction, of which an interpreter loop should account for well under 10 -- the rest is allocation. The 10-node ring is slower per hop than the 1000-node ring because `main`'s lap bookkeeping is 10% of its hops instead of 0.1%. The sieve's per-process figure is mostly queued messages: `generate` runs 1000 reductions per quantum and gets hundreds of candidates ahead of `filter(2)`.

The pre-D059 row is the measurement that motivated D059 (`docs/decisions.md`): under the slot scan, per-hop cost was O(live processes) whenever the next runnable slot lay behind the cursor, which a downward ring makes every hop. With the run queue, per-hop cost is flat in process count.

At 65535 nodes the pre-08 representation could not be allocated in a modest VM; 32768 fit. Rough per-process footprint is 1-1.5 KB blocked (see `docs/questions.md`, "Milestone 08 - Memory", "Per-process footprint"). `-s`'s "per peak live process" figure is the number to watch when 08 lands.

Where the remaining ~2 us per hop goes, in order of size (all milestone 08 territory): the message copy on send plus a second full copy of the candidate at `recvbegin`; two mallocs per call or tail call for the frame and its register array; the argument tuple and message tuple allocations; and a Plan 9 malloc lock on each of those. System time is ~0: nothing here touches the kernel.

## Milestone 08 stage 1: interned atoms (D062)

`rc bench/run.rc` on the stage-1 build (atoms interned; `NvValue` struct, per-call frame mallocs, and all message copies otherwise unchanged). Same machine as the baseline.

| shape | messages | wall | ns/message | vs baseline | reductions/dispatch | heap/peak process | atoms |
|---|---|---|---|---|---|---|---|
| ring 10 x 200000 | 2.2M | 2.89 s | 1313 | -33% | 24 | 1128 | 8 |
| ring 1000 x 2000 | 2.0M | 2.12 s | 1059 | -31% | 24 | 1343 | 8 |
| ring-up 1000 x 2000 | 2.0M | 2.15 s | 1070 | -29% | 24 | 1450 | 9 |
| waiters 1000 x 100000 | 201k | 0.22 s | 1091 | -29% | 24 | 1268 | 10 |
| waiters 10000 x 100000 | 210k | 0.27 s | 1288 | -26% | 24 | 1152 | 10 |
| sieve 5000 | 234k | 0.32 s | 1368 | -24% | 169 | 4350 | 9 |

Read: a ring hop lost about a third of its cost from removing the atom `strdup`/`free` pairs alone (`loadk 'token`, the atom inside the `recvbegin` copy, the `getelem`, the `'true`/`'false` of every test, `'undefined` on empty scans) -- consistent with the pre-change estimate of ~18 malloc/free pairs per hop, roughly six of them atoms. Ring-down and ring-up still agree. Per-process footprint fell 10-25% because blocked processes no longer hold an atom string per register. The sieve's higher heap-per-process moves with its reductions-per-dispatch (156 to 169), i.e. how far `generate` runs ahead of `filter(2)`, not with this change. What remains is stage 2-3 territory: two frame mallocs per call, the tuple mallocs, and the three remaining copies of each message.

## Milestone 08 stage 2: tagged terms, frame stack, fragment mailboxes (D061, D064, D065)

`rc bench/run.rc` on the stage-2 build: a term is one tagged word, registers live on a contiguous frame stack, a message is copied exactly once into a self-contained fragment that is the mailbox entry, `recvbegin` points into it and `recvtake` adopts it. No collector yet: each process's heap is a chunk list freed at exit. Same machine as the baseline.

| shape | messages | wall | ns/message | vs stage 1 | vs baseline | reductions/dispatch | heap/peak process |
|---|---|---|---|---|---|---|---|
| ring 10 x 200000 | 2.2M | 0.77 s | 351 | -73% | -82% | 24 | 27.9 MB (see below) |
| ring 1000 x 2000 | 2.0M | 0.60 s | 299 | -72% | -80% | 24 | 337 KB |
| ring-up 1000 x 2000 | 2.0M | 0.62 s | 308 | -71% | -79% | 24 | 337 KB |
| waiters 1000 x 100000 | 201k | 0.06 s | 310 | -72% | -80% | 24 | 24 KB |
| waiters 10000 x 100000 | 210k | 0.11 s | 513 | -60% | -70% | 24 | 6.4 KB |
| sieve 5000 | 234k | 0.09 s | 388 | -72% | -78% | 169 | 70 KB |

Read: a ring hop is now ~300 ns for 24 reductions, ~12.5 ns per reduction, which is an interpreter loop's cost rather than an allocator's. What remains per hop is one fragment malloc+copy at `send`, one tuple bump allocation, and one `free` when the receiver's heap is torn down; `move`, `getelem`, `return`, pattern bindings, and the `send` result are word copies, and `call`/`tailcall`/`return` allocate nothing. Ring-down and ring-up still agree (D059). System time is still ~0.

The heap column is not comparable to earlier rows and should not be read as per-process footprint: with no collector, every tuple a process ever built is still in its chunk list at exit, so the rings report ~300 MB of dead messages (2M hops x ~150 bytes of garbage each, including chunk-doubling slack), and the waiters shapes average the two pingers' garbage over thousands of idle processes. The per-process figure becomes meaningful again when stage 3's collector lands; the ~1.1-1.4 KB stage-1 figure is the last real one. The same garbage explains the one shape that improved less: at 10000 waiters the pingers' heaps have grown past what stays in cache, so ten times more idle processes now cost the two busy ones ~65% instead of ~12%. Expect both to move with stage 3, and re-measure `ring 32768 x 2000` then -- it was not run on this build because 65M hops of uncollected garbage will not fit.

## Milestone 08 stage 3: first automatic inline collector (M08-T04b)

User reports the memory, full regression and CLI inline-stress suites passing,
then supplies the non-stress `rc bench/run.rc` output through `/dev/snarf`.
Recorded output: `inline-gc-first.txt`. These are user measurements on the
T04b working tree, not agent-run tests or an independently identified commit.

| shape | messages | wall (stats) | ns/message | vs stage 2 | collections | host high-water bytes | bytes/peak process | largest collected live heap (words) |
|---|---|---|---|---|---|---|---|---|
| ring 10 x 200000 | 2200011 | 1.695 s | 770 | 2.19x | 347690 | 24816 | 2256 | 8 |
| ring 1000 x 2000 | 2003001 | 1.436 s | 717 | 2.40x | 307490 | 3335248 | 3331 | 11 |
| ring-up 1000 x 2000 | 2004001 | 1.482 s | 739 | 2.40x | 307123 | 2764096 | 2761 | 16 |
| waiters 1000 x 100000 | 201001 | 0.132 s | 659 | 2.13x | 11766 | 3115088 | 3108 | 18 |
| waiters 10000 x 100000 | 210001 | 0.238 s | 1136 | 2.21x | 12666 | 89391824 | 8937 | 18 |
| sieve 5000 | 234091 | 0.239 s | 1022 | 2.63x | 39129 | 694080 | 2071 | 9 |

All six runs report zero GC failures and zero process faults. The sieve
exits 669 processes explicitly, as before; those are not faults. Ring-down
and ring-up are within about 3% at 1000 nodes. The rings remain faster than
the pre-tagged-term baselines, but are substantially slower than stage 2's
uncollected bump allocation. That is a correctness/performance tradeoff to
measure, not a reason to turn collection back off.

The ring collectors run roughly once per 6.3-6.5 messages while copying
very small live sets. This points to collection frequency and fixed costs
as investigation targets; the benchmark does not isolate copying, scratch
allocation, preflight, or the extra scheduler dispatch costs. Offloading
these tiny collections to a proc is not an evidence-based optimization.

The 10-node ring now reports only 24816 host high-water bytes across more
than two million messages, rather than stage 2's accumulated garbage. But
the 10000-waiter run needs separate investigation: host high-water grows
from 3.12 MB to 89.39 MB for roughly ten times the population, and cost per
message rises from 659 to 1136 ns (72%). The earlier cache/garbage explanation
in the stage-2 commentary was a hypothesis, not a proven diagnosis; the
new result does not establish its cause either.

Do not equate largest collected live heap with total process footprint:
these samples exclude retained heap capacity, frame stacks, queued
messages, process tables and allocator overhead, and only sample processes
that collected. Host high-water is a different measurement, not evidence
by itself of a leak. Instrument those components and separate startup,
steady-state traffic and teardown before choosing a fix. Process-table
reallocation, startup compaction and allocator churn are candidates to
inspect, not conclusions from these numbers.

Disposition: T04b correctness accepted on user-run tests. Performance policy
remains provisional. Next is a bounded inline performance investigation,
then the large-live-set benchmark and D068 off-process policy. No heap-size
or offload default has been selected from this first run.

## T04p diagnostic pass: reproducing the accepted checkpoint

The T04p working tree changes no heap minimum, sizing ratio, reservation
threshold, stress rule or scheduling order. It removes three auxiliary
malloc/free pairs from the common one-frame, 64-word collection (root
view, rollback scratch, and heap descriptor), leaving to-space allocation.
Larger cases use malloc-backed scratch as before. The existing descriptor
is modified only on successful commit, so rollback remains transactional.

Process-table capacity now grows geometrically, separately from the count
of initialized slots. A lowest-possibly-free hint avoids rescanning the
live prefix during append-only creation. Lowest-slot reuse and retirement
remain unchanged. The old source performed one realloc per new slot and
N*(N-1)/2 slot examinations when creating N processes without exits; this
is a demonstrated algorithmic cost, NOT a measured explanation of all
89 MB in the first waiter run. Rerun the original shapes to establish the
combined changes' actual effect:

```rc
mk tests benchmarks
rc tests/run.rc
nervous_gcstress=1 rc tests/run.rc
rc bench/run.rc
rc bench/perf.rc
```

`mk benchmarks` only compiles/links the command and `bench/perftest`; no
benchmark is executed by mk. The agent may build, but the user must run
the scripts. T04p results are recorded below, and the user subsequently
confirmed all requested normal/stress regressions passed. These commands
reproduce the accepted checkpoint or validate a future change; no rerun
is required merely because its documentation has been updated.

### Phase-separated waiter control

`bench/perf.rc` runs fresh host processes for each case. Direct interface:

```rc
bench/perftest waiters pings busy-heap-headroom profile
```

Bounds: waiters 0..65534, pings 1..10000000, headroom 0..65536, profile 0/1.
The script compares 0/1000/10000 waiters at 100000 pings, then requests
32 and 128 words of headroom on the two busy heaps, and profiles the
10000-waiter cases at headroom 0/128. Headroom is a setup-only explicit
collection request, not a new runtime option or default. Actual initial
busy capacities are printed. No shrinking keeps them available during
traffic; larger live sets may still force growth normally.

Phases: waiters spawned (before execution), waiters blocked, two busy
processes prepared, ping-pong traffic completed, and all processes drained.
A final report after runtime free distinguishes released requested storage
from the host break, which malloc need not lower. Snapshots and printing
are outside the elapsed phase intervals. Collection counters omit startup
compaction and explicit setup pre-sizing, which are included in setup
elapsed time. Traffic validates exactly twice the requested ping count in
messages and returns the requested count.

This is a diagnostic control: waiters have no argument and are spawned by
the host, not the linked stop-chain created by `bench/waiters.nv` source.
Host-driven draining also differs. Do NOT compare its elapsed total or
bytes directly to the historical whole-program waiter result. Use
`bench/run.rc` for that comparison; use phases to distinguish startup
cost from busy-process traffic and test the collection-frequency tradeoff.

### Reading the diagnostics

- Requested dynamic storage is partitioned into process table (including
  spare capacity), exec structs, heap capacity plus chunk descriptors,
  retained stacks, adopted fragments, queued fragments and result/exit
  fragments. Heap-used and stack-used bytes are subsets, not extra bytes.
  These snapshots exclude module/atom data, allocator metadata and free
  arenas, the scheduler struct itself, and transient GC scratch. They are
  not resident memory and their sum is not expected to equal break growth.
- Table counters report growth calls, address-changing growth calls, old
  requested capacity bytes on those moves, and slot examinations during
  reuse searches. Move bytes are not allocator-internal copy telemetry.
- `profile=1` enables real monotonic elapsed timing around execution,
  collection and spawn attempts. Exec includes host callbacks and any
  nested spawn time; those columns must not be added as disjoint buckets.
  GC timing excludes startup compaction. Clock reads perturb performance,
  especially small quanta, so use the matching profile=0 case for speed.
- Timing is OFF by default, including the ordinary CLI and bench/run.rc.
  Snapshots are explicit calls, never a per-dispatch process-table scan.
  Neither the injected deadline clock nor language reduction counts are
  used as profiling clocks.

These diagnostics partition execution (including preflight) from GC but
do not yet time preflight alone. If those remaining checks dominate after
the fixed-cost reductions, profile or isolate them before changing their
reservation proof. Do not choose an offload threshold from these tiny
live sets; the large-live-set latency benchmark remains future work.

## T04p first measured results

User supplied `rc bench/run.rc` and all seven `rc bench/perf.rc` cases via
`/dev/snarf` after the T04p build. This is a single-run comparison, not a
confidence interval or an agent-executed measurement. The user separately
confirmed all requested normal/stress regressions passed after this review;
T04p is accepted. No new runtime defaults are chosen here.

### Original whole-program shapes

| shape | wall (stats) | ns/message | prior inline | change | host high-water bytes | prior high-water bytes |
|---|---|---|---|---|---|---|
| ring 10 x 200000 | 1.610 s | 731 | 770 | -5.1% | 20680 | 24816 |
| ring 1000 x 2000 | 1.347 s | 672 | 717 | -6.3% | 2210024 | 3335248 |
| ring-up 1000 x 2000 | 1.355 s | 676 | 739 | -8.5% | 2317560 | 2764096 |
| waiters 1000 x 100000 | 0.130 s | 648 | 659 | -1.7% | 1755064 | 3115088 |
| waiters 10000 x 100000 | 0.152 s | 725 | 1136 | -36.2% | 17975288 | 89391824 |
| sieve 5000 | 0.229 s | 979 | 1022 | -4.2% | 713568 | 694080 |

All six retain exactly the first-inline run's message, dispatch, reduction
and GC counts, with zero GC failures and zero process faults. The sieve's
669 explicit exits remain expected. This run therefore changes observed
cost, not the amount of bytecode work or collection frequency. Ring-up
and ring-down differ by less than 1% at 1000 nodes. Not every byte measure
improves: the sieve high-water is about 2.8% higher in this sample.

The standout result is waiters-10000: host high-water falls 79.9%, from
89.39 MB to 17.98 MB, and bytes/peak process fall from 8937 to 1797. The
whole-program waiter timing penalty is now 725/648 - 1 = 11.9%, instead
of 72.4%. Table growth/search and small-GC allocation changes were applied
together, so this comparison does not independently assign their effects.

### Unprofiled control traffic

Every traffic phase sends exactly 200000 messages and performs 5000012
reductions. Headroom affects only the two busy heaps, not the waiters.

| waiters | headroom request | initial busy capacities (words each) | traffic ns | ns/message | traffic dispatches | collections | GC input words | GC output live words |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 64 | 143868978 | 719 | 222620 | 22618 | 1408269 | 108328 |
| 1000 | 0 | 64 | 134991631 | 674 | 222620 | 22618 | 1408269 | 108328 |
| 10000 | 0 | 64 | 134438119 | 672 | 222620 | 22618 | 1408269 | 108328 |
| 10000 | 32 | 128 | 129144746 | 645 | 210667 | 10666 | 1350583 | 50662 |
| 10000 | 128 | 512 | 124590576 | 622 | 202569 | 2567 | 1311738 | 12089 |

At default busy capacity, 1000 versus 10000 blocked processes has no
measurable steady-state penalty in this sample (674 versus 672 ns/message).
The zero-waiter run is slower, so this is not evidence of a monotonic cache
effect; repeat measurements before interpreting small differences.

For the default-capacity 10000-waiter control, spawning takes 11115171 ns,
blocking 3521636 ns and draining 8895698 ns, separate from traffic. Table
creation takes 11 allocation/growth calls, 10 address changes, 1440384 old
requested capacity bytes on moved grows, and zero reuse probes. At 1000
waiters these are 7 grows, 6 moves, 88704 bytes, zero probes. The original
source's quadratic append work is absent in this diagnostic run.

Pre-sizing the two busy heaps to 512 words cuts collections by 88.7% but
traffic cost by only 7.4% relative to 64 words. Initial requested runtime
storage increases by 7168 bytes for those two heaps. This supports a
limited busy-heap experiment, not raising the minimum for every process:
applying the same extra capacity to 10000 idle heaps would add 35.84 MB.

### Where the control's memory goes

Immediately after spawning 10000 zero-argument waiters:

| component | requested bytes |
|---|---|
| Process table, 16384-slot capacity | 1441792 |
| Exec structs | 3120000 |
| Heap capacity plus chunk headers | 5360000 |
| Retained frame stacks | 5120000 |
| Adopted, mailbox, reporting fragments | 0 |
| Total | 15041792 |

Heap-used bytes are only 80000 and stack-used bytes 720000, both subsets
of the retained allocations. Host break growth is 17958744 bytes. Thus
most requested storage is ordinary retained process capacity, not live
terms. The gap is not an exact allocator-overhead measurement: break growth
also reflects free arenas, earlier allocations and uncounted host data.
The zero-waiter case needs 2896 requested runtime bytes but no new break
growth at all, illustrating why the two metrics must not be equated.

In the default 10000-waiter case, break growth is already 17958744 bytes
after spawning and remains unchanged through blocking, busy setup, 200000
traffic messages, draining and runtime free. After traffic the runtime
requests 15043408 bytes (the pinger has exited); after draining only the
1441792-byte table and 32-byte root result remain; after runtime free the
tracked requested count is zero. This is evidence against ongoing heap
accumulation in this control, not a proof about every possible allocator
leak or a reconstruction of the old 89 MB allocation history.

For busy capacities 128/512, break growth after traffic is respectively
17962880/17975416 bytes. Larger busy heaps still retain some adopted
fragments between collections, as intended.

### Profiled control: clock overhead is substantial

| busy capacity | traffic elapsed ns | ns/message | timed exec ns | timed GC ns | ns/GC attempt |
|---|---|---|---|---|---|
| 64 | 249785850 | 1248 | 165998841 | 22395597 | 990 |
| 512 | 218265584 | 1091 | 156415401 | 10729788 | 4179 |

Counts match the corresponding unprofiled cases. Profiling increases
elapsed traffic time roughly 86%/75%, so neither the timing ratios nor
ns/GC should be treated as overhead-free costs. Individual larger-space
collections are more expensive even though the aggregate collection time
falls; freeing/classifying more adopted fragments and dynamic scratch are
possible contributors, not isolated diagnoses from this experiment.

The unprofiled frequency experiment is the stronger result: removing most
collections recovers only about 7% of traffic time. Preflight, arithmetic,
call lookup, host messaging and dispatch still need examination if the
goal is to approach stage-2 throughput. In particular, source inspection
already identifies arithmetic and call-target work repeated after
reservation. A bounded attempt to remove that duplication while preserving
the reservation proof is the recommended next throughput experiment, not
a mandatory prerequisite for off-process correctness. Do not weaken checks
or offload tiny collections merely to chase a throughput number.

Disposition: T04p is an accepted save point on user-confirmed passing tests
and the recorded measurements. Implementation is paused at the user's
request; future tasks in STATUS are planned/unassigned. No new heap minimum,
sizing rule or offload threshold has been accepted. The remaining offload
measurement is a large-live-set latency baseline, not another repetition
of tiny-heap throughput alone.

## M08-T04r: large-live-set latency baseline

Every measurement above uses a tiny collected live set (the largest recorded, from stage 3, was 18 words) and every benchmark and the CLI hardcode `gcoffload = 0` (never off-process). None of it can justify an offload threshold: off-process collection exists to protect *other* processes from one *large* collection's pause, and nothing so far has a large collection to measure against.

`bench/largelive.c` (`mk benchmarks` builds it as `bench/largelive`) is that fixture. One "owner" process holds a big live tuple (`retainwords`) across tail calls while repeatedly allocating and discarding garbage (`churn` words per outer iteration, `iterations` outer iterations total), so every collection of its heap has to copy the whole big tuple -- the scenario D068's off-process mechanism was designed for, which nothing measured before this exists. `peers` trivial echo processes (receive `'tick`, send `'tock` to themselves, block again) sit otherwise idle; the host times each one's round trip by driving `nvschedstep` until the global sent-message counter advances by 2, the same `nsent`-delta technique `bench/perftest.c` already uses to verify counts, repurposed here as a per-round clock.

Correction: an earlier draft of this section claimed "peers never allocate, so any latency this fixture finds is attributable to the owner." That is wrong -- `recvtake` adopts each 1-word tick/tock fragment onto a peer's own heap (D064), so a peer's heap does slowly grow and will itself eventually collect, tiny and cheap but real. This matters for choosing `gcoffload` in a run: a threshold low enough to also catch a peer's own tiny heap confounds the owner-only comparison this fixture exists to isolate. Worse, chasing this down surfaced a real scheduler bug, not just a fixture wording error: see "False idle when every runnable slot was collecting" in `docs/decisions.md`'s D074 section, found via this fixture and fixed in `lib/sched.c`. `bench/largelive.rc` therefore does not use `gcoffload=1` ("always off-process", peers included) as a normal case; it uses a threshold comfortably above any peer's own heap size and below `retainwords`, so only the owner's collections move off-process.

Each run measures two phases against the same spawned peers: `baseline` (before the owner is spawned) and `loaded` (once it is running), reported as full distributions -- min/mean/p50/p90/p99/p99.9/max, not just an average -- so the baseline-to-loaded delta is the measurement-overhead control STATUS's task description asked for, isolating the owner's effect from fixed round-trip/dispatch cost without needing a second invocation compared by hand. `gcoffload` is a direct CLI argument (word units, same meaning as `NvLimits.gcoffload`): 0 is never off-process (today's only reachable value anywhere else in this tree), a mid-range threshold isolates the owner (see above), and any other value is a candidate. `retainwords`, `churn`, `iterations`, `peers`, and `rounds` are independent dials, so the same tool measures forced-inline, off-process-above-a-threshold, and other candidates without changing what workload is being measured.

```text
mk benchmarks
rc bench/largelive.rc
```

`bench/largelive.rc` runs a 50000-word live set and a 500000-word live set, each at `gcoffload` 0 and a threshold that catches only the owner (plus one more candidate at 50000 words), 200 peers x 200 rounds (40000 round trips per phase). This is a measurement tool, not a policy change: it selects no default and alters no runtime behavior anywhere else. `mk` only compiles/links it; the user must run the script and report the output for these results to be recorded here, exactly as every other section in this file was populated. No result is fabricated in its absence.

Interpretation note before the first real run: expect `loaded`'s p50 to jump well above `baseline`'s even with no GC pause involved at all -- an owner that never blocks shares the FIFO run queue with peers one scheduler quantum at a time (D059), so a peer waiting behind even one of the owner's ordinary (uncollected) quanta pays that quantum's dispatch cost as ordinary latency. That is ordinary quantum-sharing, not a collection pause. The GC-attributable cost is what shows up as extra tail beyond that baseline shift -- p99/p99.9/max, and specifically whatever grows between `gcoffload=0` and a threshold that moves the owner's collections off-process. Report both: the p50 shift (scheduling, expected, not a GC finding) and the tail shift (the actual measurement this fixture exists for).

Once run, record here: whether `gcoffload=0`'s `loaded` p99/p99.9/max show a visible tail over `baseline` at each live-set size, beyond the p50 quantum-sharing shift (evidence a large inline collection is a real, not merely theoretical, pause); whether an owner-only off-process threshold's tail is smaller, larger, or about the same (whether the fork's own cost is negligible next to the pause it replaces, as D068's rationale assumed, or is itself now the dominant cost at these sizes); and the owner's own collection count/live-words (printed directly from its `NvExec`, not the scheduler-wide aggregate, which also includes every peer's own tiny collections) from each run. T04d's job is choosing a default `gcoffload` value and any other constants from this data; this section's job is only to record what was measured.

### Repeated runs (M08-T04d): a real, confirmed crossover, bracketed not located

`rc bench/largelive.rc 3` (after the `-o`/`$nervous_gcoffload` CLI plumbing and `bench/largelive.rc`'s repeat-count support were added) ran each of the five shape/`gcoffload` rows three times back to back. `rc tests/run.rc`, `nervous_gcstress=1 rc tests/run.rc`, and `nervous_gcstress=1 nervous_gcoffload=1 rc tests/run.rc` (the last one genuinely new coverage: the entire test suite forced through off-process collection via the CLI default, not reachable before this session) all passed in full across every invocation, including the new deterministic `holdfalseidle` regression for the D074 amendment. Three runs per row, not a rigorous confidence interval, but enough to tell a real effect from the single-run noise the previous section flagged and correctly declined to act on.

| retainwords | gcoffload | loaded p50 (ns), 3 runs | loaded p99.9 (ns), 3 runs | loaded max (ns), 3 runs | owner's own collections, 3 runs |
|---|---|---|---|---|---|
| 50000 | 0 (inline) | 14558 / 14713 / 15100 | 206058 / 209852 / 206986 | 289379 / 307576 / 283261 | 196 / 196 / 196 |
| 50000 | 1000 (off-process, owner only) | 15642 / 14635 / 15332 | 461209 / 450445 / 462912 | 693208 / 694989 / 771108 | 150 / 111 / 142 |
| 50000 | 25000 (off-process, owner only) | 14635 / 15022 / 15100 | 420710 / 460977 / 455944 | 659833 / 688949 / 633582 | 101 / 116 / 121 |
| 500000 | 0 (inline) | 14713 / 14713 / 14325 | 48010 / 48630 / 47081 | 4627733 / 4328211 / 4395735 | owner exits before report every run (rootstate Done) |
| 500000 | 1000 (off-process, owner only) | 929 / 929 / 929 | 23696 / 27645 / 24160 | 2102621 / 2726368 / 1741304 | 5 / 7 / 6 |

Reading this with the repeats in hand, not just one sample:

- **The 25000 row's earlier single-run p50 anomaly (2478 ns) is resolved as noise, not a real effect.** All three repeats show p50 approximately 14.6-15.1k ns, matching every other 50000-word row. Closed.
- **At retainwords=50000, off-process collection makes the tail consistently, repeatably worse -- roughly 2.2x, at both thresholds tried.** p99.9 goes from approximately 206-210k ns (inline) to approximately 420-463k ns (off-process); max goes from approximately 283-308k ns to approximately 634-771k ns. This holds in all 6 off-process runs (3 at gcoffload=1000, 3 at gcoffload=25000) against all 3 inline runs. The threshold *value* (1000 vs 25000) barely matters here -- both land in the same worse range -- which is itself informative: what matters is whether the collection being offloaded is big enough to repay the fork, not exactly where the threshold is set.
- **At retainwords=500000, off-process collection makes p99.9 and max consistently, repeatably better.** p99.9 roughly halves (48k to approximately 24-28k ns); max drops to roughly a third to a half (4.3-4.6M ns to 1.7-2.7M ns). This direction is real: the worst-case pause is genuinely smaller under off-process at this live-set size, in all 3 repeats.
- **Fixture defect in the 500000 rows, found while writing this up -- record it, don't paper over it:** at churn=200/iterations=4000, the *inline* owner (gcoffload=0) finishes all 4000 iterations and exits *during* the loaded phase's 40000 round trips every single run (`rootstate Done` before the report, every time) -- so a fraction of those round trips were measured with no owner running at all. Meanwhile the *off-process* owner (gcoffload=1000) is still mid-run at the report (5-7 collections, nowhere near 4000 iterations) -- it made far less progress in the same wall-clock window, consistent with its own collector children taking real CPU away from it. The two rows are measuring different-duration workloads, not identical ones observed two ways. This means: the max/p99.9 *direction* above is trustworthy (the worst inline pause is real and happened while the owner was genuinely alive and colliding with peers), but **the p50 collapse to a flat 929 ns is not "off-process made peers fast" -- it is mostly "the off-process owner barely ran, so peers rarely contended with it at all."** Do not read the 500000 p50 comparison as a real per-round-trip latency win; read only p99.9/max from those two rows. A future run that raises `iterations` for the 500000 shape (e.g. to 40000, so neither owner finishes early) would remove this confound, but is not needed to reach the decision below.

**Decision (M08-T04d): `gcoffload` default stays 0 (never off-process), unchanged.** The crossover between "off-process hurts" (50000 words, confirmed) and "off-process helps" (500000 words, confirmed on p99.9/max) is real but only *bracketed*, not *located* -- somewhere between 50000 and 500000 words, and this data cannot say where, because the threshold value itself barely moved the result at the small end (see above). Picking any specific positive default between those two brackets would be guessing at a number this evidence does not support, which is exactly what this section declined to do with one run and still declines to do with three. Concretely: every workload this tree currently exercises (every existing benchmark and test) has a live set far smaller than even the 50000-word "hurts" bracket, so 0 costs nothing today and a wrong positive guess would actively regress every one of them by roughly 2x tail. See `docs/decisions.md` (D075) for the full record, `docs/questions.md` for what would reopen this (a real workload with a live set past roughly 100k words, or the persistent-collector-pool mechanism refinement, which would move the crossover left rather than require guessing a threshold). `NvGcsweepcap = 8` (the idle-sweep per-pass launch cap) is left unmeasured and explicitly provisional: this fixture's peers never grew large enough to trigger the sweep path at all, so it was never exercised under real load.

## M09-T05: latency isolation on expensive terms (R3 preparation)

`../docs/history/REVIEW-impressions.md`'s third isolation leg, now in R3's scope, asks whether one process's expensive term operations can stall everyone else. `bench/latency.c` (`mk benchmarks` builds it as `bench/latency`) takes the first numbers. Measurement only: no mechanism or default changes.

```text
mk benchmarks
rc bench/latency.rc        # part 1, then hop at depths 8/12/16
bench/latency              # part 1 only
bench/latency hop depth peers rounds
```

**Part 1 -- host-side term-API cost.** A shared chain is `x0 = 5`, `x(k+1) = ${x(k), x(k)}`: `d` tuple objects, but `nvtermequal`, `nvtermprint` and `nvfragcopy` have no visited set, so each walks both elements into the same subtree, which is 2^(d+1)-1 node visits. For each depth in 1..24 it times equality of two chains built independently in separate heaps (so the identical-word fast path never fires), print into `/dev/null`, and fragment copy (unshared, 3(2^d-1)+1 words). It reports min/median of 11 samples plus each call's return value. A linear chain probe at depth 255/256 shows the `NvMaxtermdepth` limit, which is unreachable in finite time on a shared chain. Note `nvfragcopy`'s `maxwords` of 0 is a zero budget, not unlimited; the fixture passes `~0ULL`. The depth-24 row dominates the runtime, and its copy allocates about 400MB per sample; trim `depths[]` if the machine cannot spare that.

**Part 2 -- hop latency with a hog.** `peers` echo processes, as in `bench/largelive.c`, are timed per round trip in a `baseline` phase, then again in a `loaded` phase while a hog process evaluates `a == b` on two independently built depth-`d` shared chains in a loop, checking its mailbox with `receive { 'stop => 'ok; after 0 => ... }` so the host can stop it cleanly and the loaded phase never outlives the hog (avoiding the T04r duration mismatch). `run()` in `lib/exec.c` charges one reduction per instruction, so one equality costs one reduction however many nodes it walks. The fixture prints the host cost of one equality at that depth, and the hog's reduction count after the loaded phase, to relate peer latency to equality cost.

Interpretation, before the first run: if the hog's `receive ... after 0` keeps it runnable within one quantum (1000 reductions), one dispatch can run on the order of hundreds of equalities, and the loaded tail should scale with roughly 2x per depth level times that count. If the timeout ends each dispatch, the tail should track about one equality. Either is a finding for R3: a single instruction whose cost is exponential in term depth is not bounded by the reduction quantum. Record: host equality cost per depth (part 1 and each hop header); baseline vs loaded p50/p99/max per depth; the hog's reductions; and whether `loaded` max is approximately (equalities per dispatch) x (host equality cost).

Three pre-run risks were checked against source before the first run (coordinator review, no run involved): (1) the fragment word-count formulas -- `fragcount` in `lib/value.c` has no visited set and charges `1+n` words per tuple visit with immediates costing 0, so a shared depth-d chain is `3(2^d-1)` body words and `nvfragwords` adds one root word; the linear chain is `2d+1`; the depth guard is `depth > NvMaxtermdepth` with the root at depth 1, so linear 255 completes and 256 is refused. Both formulas in `latency.c` match. (2) The scheduler cannot report `Idle` mid-round-trip: `nvprocrecvwaitdeadline` (`lib/process.c`) returns 1 for an already-expired armed deadline and leaves the process `Prrunning`, so the hog's `after 0` never parks it in `Prwaiting`; each loaded round trip is one full hog quantum then one peer dispatch. (3) `a == b;` is an ordinary expression statement (`parseblock` in `lib/parse.c` accepts any expression followed by `;`). What remains genuinely unverifiable without running is the numbers themselves.

### First run (M09-T05 results)

User ran `rc bench/latency.rc` on the M09-T04 working tree plus the R3-F02 guard in `lib/value.c` (which is not on any path this benchmark times) and supplied the output via `/dev/snarf`. One run per row, not a confidence interval. The fixture ran to completion: the fragment word-count checks did not abort, no round trip saw an unexpected scheduler state, and no process faulted.

**Part 1.** Nanoseconds, min/median of 11 samples; `ret` columns are the return values.

| shape | depth | node visits | eq min | eq med | print min | print med | copy min | copy med | eq/pr/cp ret |
|---|---|---|---|---|---|---|---|---|---|
| shared | 1 | 3 | 250 | 292 | 416 | 458 | 333 | 375 | 1/0/0 |
| shared | 2 | 7 | 250 | 291 | 500 | 542 | 333 | 375 | 1/0/0 |
| shared | 4 | 31 | 500 | 500 | 1541 | 1625 | 625 | 667 | 1/0/0 |
| shared | 8 | 511 | 3083 | 3125 | 17917 | 18333 | 5125 | 5333 | 1/0/0 |
| shared | 12 | 8191 | 53125 | 53874 | 258583 | 267708 | 70333 | 70624 | 1/0/0 |
| shared | 16 | 131071 | 617998 | 643373 | 2886324 | 3179489 | 809747 | 818622 | 1/0/0 |
| shared | 20 | 2097151 | 7070610 | 7236817 | 40801228 | 41545559 | 11039221 | 11492678 | 1/0/0 |
| shared | 24 | 33554431 | 115726373 | 118957945 | 652890145 | 660205803 | 187514286 | 189534919 | 1/0/0 |
| linear | 255 | 256 | 1958 | 2042 | 3709 | 4166 | 3084 | 3167 | 1/0/0 |
| linear | 256 | 257 | 1916 | 2041 | 3750 | 3875 | 1459 | 1583 | -2/-2/-2 |

Read: the exponential is confirmed -- every four levels of depth cost about 16x (equality 3.1us at depth 8, 53us at 12, 618us at 16, 7.1ms at 20, 116ms at 24) for a term that is only d tuple objects. Per node visit: equality ~3.5ns, fragment copy ~5.6ns, print ~19.5ns (Bprint per node into /dev/null). At depth 24 one equality is 116ms, one print 653ms, one copy 188ms and ~400MB. The linear probe behaves as documented: depth 255 completes, depth 256 returns `NvTermlimit` (-2) from all three traversals, and the refused copy costs less than the accepted one (1.5us vs 3.1us) because it allocates nothing.

**Part 2.** Round-trip nanoseconds per peer; the hog evaluates `a == b` on two independently built depth-d shared chains in a `receive ... after 0` loop.

| depth | peers x rounds | host eq (ns) | baseline p50 / p99 / max | loaded min / p50 / p90 / p99 / max | loaded mean | hog reductions | reductions per round trip |
|---|---|---|---|---|---|---|---|
| 8 | 4 x 500 | 2541 | 459 / 2167 / 3708 | 9209 / 57542 / 74334 / 113499 / 157041 | 61845 | 863353 | 432 |
| 12 | 4 x 200 | 33791 | 500 / 2000 / 2500 | 8250 / 1772036 / 2034285 / 2606492 / 2655116 | 1002195 | 414549 | 518 |
| 16 | 2 x 50 | 545207 | 500 / 2042 / 2667 | 7375 / 27162829 / 31287023 / 55903902 / 57535146 | 27659385 | 88848 | 888 |

Read, with the mechanism traced in source rather than guessed:

- **The loaded p50 is not the reduction quantum's doing alone.** `run()` (`lib/exec.c`) charges one reduction per instruction and `a == b` is one `testeq`, so the README's pre-run prediction -- about (1000 / instructions-per-iteration) equalities per hog dispatch -- would give ~1000 reductions per round trip. The measured 432/518/888 are lower because every call, including the hog's tail call `hog(a, b)`, allocates a 3-word argument tuple (`Otuple`, reserved in `prepare()`), so the heap fills after roughly (headroom / 3) iterations and `prepare` returns `NvCollect`, ending the dispatch early. A hog dispatch is therefore **min(quantum, heap headroom)**, and the live set (two chains, 6d words) sets the heap's capacity and hence the headroom.
- **Depth 8** (small heap): every dispatch is collection-limited at ~22 iterations; 432 reductions per round trip, p50 57us ~= 22 x 2.5us, mean ~= p50 (unimodal).
- **Depth 12**: headroom is about one quantum, so hog dispatches alternate long (quantum-limited: 1.77ms = 50 equalities x 34us) and short (the few iterations left before the next collection: ~8us). Mean 1.0ms is half the p50 and reductions per round trip 518 ~= (1000 + ~36) / 2. Bimodal, exactly as this predicts.
- **Depth 16**: headroom exceeds a quantum, so ~89% of round trips carry a full 1000-reduction hog dispatch (27ms = 50 x 545us). The p99/max of 56-58ms are round trips in which the *peer* itself hit `NvCollect` (adopting its tick fragment, building its call tuple) before sending `'tock`, letting the hog run a second quantum in between.
- Implied instruction count per hog loop iteration: ~20 (1000 / 50). Inferred from the ratios, not counted from a disassembly.
- The loaded `min` of 7-9us at every depth (vs 0.5us baseline) is a short hog dispatch plus one inline collection of a ~100-word heap.

**The R3 finding.** At depth 16 a single process evaluating `==` on a 16-deep shared term stalls every other process on the scheduler by 27ms median and 58ms worst case -- about 54,000x the unloaded p50 -- and the reduction quantum places no bound on it, because the cost is inside one instruction. It scales as 2^d per equality times up to 50 equalities per quantum; extrapolating from part 1, a depth-24 hog would hold the scheduler for several seconds per dispatch. Today the *GC preflight* is the only thing that shortens a hog's dispatch, and only when the heap is small. This is the third isolation leg (fault, memory, latency) measured for the first time; R3 owns deciding whether a mechanism (work-sensitive charging of traversal instructions, a resumable/bounded traversal, or a depth or node-visit ceiling on equality/print/copy as `NvMaxtermdepth` already is for the linear case) is required before milestone 10, and R4 inherits whatever latency property R3 settles on. Also worth carrying into R3: `print` is 5-6x more expensive per node than equality and is a blocking host write, so the same shape through `print` is worse still.

### D080 build (work charging): prediction and result

D080 (`docs/decisions.md`) charges traversal visits to reductions at 8 per reduction and adds an optional per-traversal ceiling. The prediction, written before the rerun: part 1 unchanged (host-side calls go through the uncounted names). Part 2: each hog equality at depth d costs about 2^(d+1)/8 reductions on top of ~20 instructions per loop iteration -- 64 / 1024 / 16384 at depths 8 / 12 / 16 -- so at 12 and 16 one equality exceeds the 1000-reduction quantum and a hog dispatch is one equality; at 8 a dispatch is ~12 equalities. Expected loaded p50 ~30 us / ~34 us + overhead / ~0.55 ms; hog reductions per round trip ~1000 / ~1044 / ~16404; the depth-12 bimodality gone.

Result (user ran `rc bench/latency.rc` on the D080 build, before the VISIT-macro change noted below; same one-run-per-row caveat as the first run):

| depth | peers x rounds | host eq (ns) | baseline p50 | loaded min / p50 / p90 / p99 / max | loaded mean | hog reductions | per round trip | first run p50 / max |
|---|---|---|---|---|---|---|---|---|
| 8 | 4 x 500 | 2208 | 459 | 8209 / 38458 / 41042 / 76249 / 90958 | 39355 | 2052848 | 1026 | 57542 / 157041 |
| 12 | 4 x 200 | 43833 | 500 | 1458 / 42916 / 45083 / 82708 / 92291 | 42909 | 830051 | 1038 | 1772036 / 2655116 |
| 16 | 2 x 50 | 733434 | 500 | 1833 / 745663 / 951454 / 1506743 / 1519910 | 761774 | 1607911 | 16079 | 27162829 / 57535146 |

Read: every prediction held. Reductions per round trip are 1026 / 1038 / 16079 against ~1000 / ~1044 / ~16404 -- the hog is now quantum-limited at every depth, and the count confirms one equality per dispatch at 12 and 16 and ~12 per dispatch at 8. Loaded p50 fell 1.5x at depth 8 (GC-limited before, so it was already short), **41x at depth 12** (1.77 ms -> 43 us) and **36x at depth 16** (27.2 ms -> 746 us, which is exactly one equality at this run's host cost of 733 us). Mean equals p50 at depth 12: the GC-preflight alternation is gone because the quantum ends before the heap fills. Worst case fell from 57.5 ms to 1.5 ms at depth 16; every p99/max is two hog dispatches (the peer itself hitting `NvCollect` before sending `'tock`), as before, but two small ones. The `min` of 1.5-1.8 us at 12 and 16 (vs 7-9 us before) is a hog dispatch that hit `NvCollect` on its first iteration and collected a nearly empty heap.

Part 1 was **not** unchanged: equality came out 1.3-1.5x slower at depth >= 8 (618 us -> 879 us at depth 16), copy and print only 5-15% slower. Run-to-run noise is real in these numbers (the depth-8 host equality in part 2 got *faster*, 2541 -> 2208 ns), but the one code change on the uncounted path was a function call per node visit to discover that the work pointer is nil, and 7c does not inline; equality is the tightest of the three loops, so it would show there most. That check is now a macro (`VISIT` in `lib/value.c`); the next `latency.rc` run's part 1 will say whether that was the cause. It does not affect part 2's conclusion either way, since the hog's cost per equality is measured, not assumed.

What this settles for R3/R4: a traversing instruction's cost is now visible to the scheduler as reductions, exactly and deterministically. What remains true: one equality's own latency is unchanged (746 us at depth 16, 144 ms at depth 24 in this run), which is what the `-w` ceiling exists for.

Add a row here whenever a change is meant to move these numbers, with the build it was measured on.

## Comparing runs: `bench/benchcmp` and `bench/runs/`

The tables above were compared by hand against prose, which does not scale and has no notion of "same work, different cost". From M10 on, a `bench/run.rc` capture is saved as a file and compared by a tool:

```text
rc bench/run.rc >[2] bench/runs/<tag>-small.txt     # save a run (everything of interest is on stderr)
bench/benchcmp bench/runs/<tag>-small.txt           # table of one run
bench/benchcmp bench/runs/<old>.txt bench/runs/<new>.txt   # table of new, with a delta line per shape
bench/benchcmp -t 5 old.txt new.txt                 # flag cost changes at 5% instead of the default 10%
```

`benchcmp` (`bench/benchcmp.c`, built by `mk benchmarks`) reads the `== path main args` headers and the `stats:` lines and ignores everything else. It splits the fields into two classes and treats them differently, which is the rule every section above states in prose: **counts** (spawned, peak live, completed, faulted, exited, dispatches, reductions, messages sent, dropped, collections, GC failed, atoms) must match exactly between two runs, or the program did different work and the cost columns are not comparable -- any difference is printed as `counts: CHANGED name old->new` and the exit status is `counts`; **costs** (wall, ns/message, host high-water, bytes per peak process) are measurements, printed as `old->new (+N.N%)` and flagged with `!` past the threshold. The last line is `N shapes compared, M count changes, K cost flags`. A field missing from a truncated capture prints `-` and is skipped in deltas, never treated as zero.

Saved captures: `T00b-small.txt` (below) is the first. The T04b/T04p runs above exist only as README tables, so the first tool-based comparison will be against T00b.

## M10-T00b step 1: NvSched split (first saved capture)

User ran `rc bench/run.rc` on the T00b-step-1 working tree (segmented process table D082 from T00a, `NvSched` split with `nsched = 1`) and supplied the output via `/dev/snarf`; saved as `bench/runs/T00b-small.txt`. One run per row. Compared by hand against the T04p table, the last whole-program `run.rc` row above:

| shape | messages | wall | ns/msg | T04p ns/msg | change | high-water | T04p high-water | change |
|---|---|---|---|---|---|---|---|---|
| ring 10 x 200000 | 2200011 | 0.902 s | 410 | 731 | -44% | 98488 | 20680 | +376% |
| ring 1000 x 2000 | 2003001 | 0.764 s | 381 | 672 | -43% | 2286432 | 2210024 | +3.5% |
| ring-up 1000 x 2000 | 2004001 | 0.760 s | 379 | 676 | -44% | 2344336 | 2317560 | +1.2% |
| waiters 1000 x 100000 | 201001 | 0.072 s | 360 | 648 | -44% | 1740480 | 1755064 | -0.8% |
| waiters 10000 x 100000 | 210001 | 0.085 s | 405 | 725 | -44% | 17458568 | 17975288 | -2.9% |
| sieve 5000 | 234091 | 0.126 s | 542 | 979 | -45% | 756112 | 713568 | +6.0% |

Read: message and collection counts are identical to the T04b/T04p runs digit for digit, with zero faults and zero GC failures, so the bytecode work and collection frequency are unchanged and the cost columns are comparable. Ring-up and ring-down agree within 0.5% (D059 holds). Two results are not noise but are also **not** attributable to T00a/T00b:

- **The uniform ~44% per-message speedup** spans everything between T04p and this tree -- all of M09 (D080 work charging, the `VISIT` macro, exec changes) and possibly a different machine -- because no `run.rc` capture was taken after M09. Reductions per dispatch also moved (24 -> 20/21/23, sieve 169 -> 55), which is D080's reduction accounting, not a scheduling change. This capture is the new baseline; the next change that intends to move these numbers should compare against it with `benchcmp`, and any interim run on a pre-T00a tree would locate the speedup if that matters.
- **ring 10's host high-water is 4.8x higher** (98488 vs 20680 bytes; 8953 per peak process). This is D082's chunk granularity: the segmented table allocates whole `NvProcchunk`-slot chunks, so an 11-process program pays for one full chunk it mostly does not use. At 1001 processes the effect is +1-3.5%; at 10002 it is -2.9% (chunk rounding beat the old geometric over-allocation). A known step function in the small-process footprint, not a leak; the per-process figure at 1000+ processes is the one to watch.

Disposition: T00b step 1 shows no cost regression against T04p on any shape and unchanged work counts. The three suite invocations remain the correctness acceptance.

## M10-T01: N schedulers under the global lock (correctness capture; T03 owns the measurement)

`bench/runs/T01-small.txt` is the N=1 `run.rc` capture on the accepted T01 tree (round 3, `STATUS.md`); `bench/benchcmp bench/runs/T00b-small.txt bench/runs/T01-small.txt` reports 6 shapes compared, 0 count changes, 0 cost flags: every shape within +-2.6% on wall and ns/message. The global lock is not taken at N=1 (`NvScheduler.locking`), which is why; round 1 of T01 took it unconditionally and cost +13-17% wall on every message-bound shape, and that build's numbers are deliberately not recorded here. The one visible byte change is ring 10's high-water, +8.3% (98488 -> 106680), from the malloc'd `NvScheduler` and Biobufs the forked schedulers need (D087); it is a fixed cost, invisible at 1000+ processes.

The `-p` runs below were made once each, by the user, to accept correctness -- they are not the T03 measurement, which will add `-p 1/2/4` rows to `run.rc`, fix `bench/cpubound.nv` (see below) and record repeats. They are recorded so T03 has the shape of the first numbers.

| shape | -p | wall | N=1 wall | result | steals | sleeps (per sched) | lock acquisitions | note |
|---|---|---|---|---|---|---|---|---|
| sieve 5000 | 4 | 0.690 s | 0.129 s | correct | 168+178+148+133 taken | 4 / 6 / 3 / 3 | ~296K each | work spread evenly: 16.5K/15.9K/14.6K/14.6K dispatches |
| ring 1000 x 2000 | 2 | 1.303 s | 0.832 s | 2000000 | 18 | 33903 / 34021 | 16.3M + 0.4M | sched 1 owns the 18 nodes it stole during build; every hop through one is a remote wake + kick + sleep |
| ring 1000 x 2000 | 4 | 1.485 s | 0.832 s | 2000000 | 39 | ~40K / 12K / 26K / 26K | 16.0M + ~0.8M | same shape, three remote owners |
| cpubound 4 x 700000 | 4 | 0.886 s | 0.60 s | 5600000 | 4 | 1 / 2 / 3 / 2 | ~650K total | no speedup; sched 2 got 0 dispatches |

Read, briefly, since T03 will do it properly: (1) every shape is *slower* at N>1 than N=1, and the rows say where the time goes -- about 8 lock acquisitions per ring hop (the D081 stage-1 lock, uncontended: 0 ns waited, so it is the acquisition itself and the cache traffic, not queueing) plus one idle/kick/sleep cycle per cross-scheduler hop; that is the stage-2 number D081/D088 said to measure before splitting anything. (2) `cpubound.nv` cannot show a speedup as written: 215385 collections for 215393 dispatches -- each worker's 11-word live set plus one 3-word tuple per iteration fills D069's 64-word minimum space every ~20 iterations, so the fixture measures dispatch+collect, not CPU. T03 needs a variant with a bigger live set (or a measured case for a larger minimum space) before `-p` can be judged on CPU-bound work. (3) Ring at `-p 2` was 1.93 s in round 1 with ~120K steals; `NvStealmin = 2` (D083 amendment) took the steals to 18 and the wall to 1.30 s. (4) sieve `-p 4` in round 2 slept 118 times per scheduler; round 3's own-queue re-check (D085 amendment) took that to 3-6.

[Journaled counter load, latency and recovery](counter-load.md)

[Two-node 9P counter recovery under load](counter-recovery/README.md)
