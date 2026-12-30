# Resume work on Nervous

The checkout on limb (9front/arm64) is `/usr/dave/work/nervous`. M35 covers the experimental ARM64 and AMD64 JIT backends. [Milestone and task ledger](STATUS.md)

## Last acceptance

- **M47 shared JIT on 9front ARM64 and AMD64.** [Opt in](tools/jit/README.md#multicore-on-9front) with separate switches for shared code, loops and AVL. Zombie passed 598 regular and 239 JIT checks. Limb passed 255 JIT checks. [Two guarded callbacks](bench/runs/m47-callbacks/amd64/README.md) remove the warmup-order penalty in mixed folds. [Paired watchdog runs](bench/runs/m47-zombie/shared/README.md) compare one, two and four schedulers.

- **Unordered hash maps.** Import [hashmap](docs/collections.md#unordered-hash-maps) with `-L lib` for persistent unordered dictionaries. Ordered `maps` is unchanged. Rebuild before running saved programs using the [new instructions](docs/bytecode.md#hash-map-instructions). The full suites passed 597 checks on each host. `mk jit-check` passed 175 on limb and 159 on zombie in the isolated hashmap build. [Focused checks](tests/process/hashmap.rc)

- **M46 resident jobs.** [Run the example](docs/jobs.md#keeping-a-writer-online) or [repeat the LAN trial](milestones/46-resident-jobs.md#reproduce). With limb disconnected, zombie finished four jobs on the original writer. A fresh client verified all four results with no new journal records. The service currently accepts one authenticated peer at a time.

- **Build workers.** [Paired builds](docs/jobs.md#paired-builds-from-limb) use Forge for ARM64 and zombie for AMD64. Both passed 592 checks on attempt one. [Evidence and timing](bench/runs/m46-jobs/paired.md). The Mac runner also passed the interpreter and ARM64 JIT checks with fresh saved bytecode.

- **M45 durable worker deadlines.** [Set a deadline per attempt](docs/jobs.md#worker-deadlines) or [run the two-host check](milestones/45-durable-jobs.md#reproduction). All 590 ordinary checks on limb and the full LAN regression passed. Zombie retried only idempotent jobs, drained the queue after four deadline faults and retained both uncertain outcomes across restart. Earlier state directories need [the pending files](docs/jobs.md#try-it-on-9front).

- **M44 per-client isolation.** [Set a threshold](docs/pool.md#per-client-failure-isolation) with the seventh argument to `pool.start`. All 571 ordinary checks on limb and the [LAN regression](milestones/44-bounded-services.md#per-client-failure-isolation) passed. After three faults A was quarantined across both gateways. B's queued jobs finished, with two of five pool credits left.

- **M44 restart budgets.** [Bound replacements](docs/pool.md#restart-budgets) with `pool.start(width, pending, f, ns, maximum, period)`. All 570 ordinary checks on limb and the [LAN regression](milestones/44-bounded-services.md#restart-budgets) passed. After A's third crash B's queued work was rejected and its running jobs completed.

- **M44 worker deadlines.** [Limit a callback](docs/pool.md#worker-deadlines) with `pool.start(width, pending, f, ns)`. Rebuild the runtime and saved bytecode together. [The two-peer test](milestones/44-bounded-services.md#stuck-workers) expired all four workers on limb and completed the waiting zombie request without replay.

- **M44 submitted work.** [Wait for a reservation and dispatch by peer](docs/pool.md#scheduling-submitted-jobs). A submitted 36 jobs on limb. B ran on the first available turn after submission. All four workers were serving A again with 30 jobs still queued. [Repeat the LAN test](milestones/44-bounded-services.md#submitted-work).

- **M44 distributed admission.** [Reserve before sending a job](docs/pool.md#distributed-admission). Zombie filled all 36 places on limb. Hanging up SSH released every ticket before lease expiry. Two independent zombie peers then shared all 36 places, the second completed a job, and the first reclaimed all 36. Use the same [local peer label](docs/pool.md#sharing-reservations-between-peers) for aliases. [Run the focused LAN regression](milestones/44-bounded-services.md#distributed-admission).

- **M44 bounded workers.** [Start a local pool](docs/pool.md) with four workers and 32 pending tickets. The ordinary suites and focused GC stress checks passed on limb and zombie. [Compare throughput, memory and p99](bench/runs/m44-pool/README.md).

- **M43 native callbacks on zombie.** Both ARM64 and AMD64 now [inline eligible callbacks](tools/jit/README.md#guarded-callbacks) within a single compiled loop. Both full suites passed on each host. [AMD64 results](bench/runs/m43-calls/amd64-inline/README.md) put the named and capturing folds at 64 and 67 ms, versus 55 ms for the handwritten loop. Use `nervous_loopjit=1 ./nervous-jit -p 1` and set `nervous_callbackjit=0` for the control.

- **M43 on zombie.** The collection and callback changes passed both full suites (555 checks each) and all 132 JIT checks on 9front/amd64. [Fallback measurements](bench/runs/m43-calls/amd64/README.md) compare register entry with the previous interpreter and JIT using identical saved bytecode. The named and capturing folds took 43% and 42% less time in the interpreter. This run predates AMD64 inlining.

- **M43 callback execution on limb.** Both suites passed 555 checks each and `mk jit-check` passed 148. [Register entry](docs/bytecode.md#indirect-register-entry) works in the ordinary interpreter. [Guarded inlining](tools/jit/README.md#guarded-callbacks) needs the opt-in loop JIT with one scheduler. Both list folds matched the 21 ms handwritten JIT median over 8,388,608 elements. [Measurements and reproduction](bench/runs/m43-calls/README.md). The earlier Mac results predate this change.

- **M43 library.** [Iteration, queues and line folds](milestones/43-collections.md#iteration-and-queues) passed both 554-check suites and all 139 JIT checks on limb. [Run the library measurements](bench/runs/m43-library/README.md) to compare handwritten recursion, direct calls and callbacks.

- **M43 initial collections and functions.** Both full suites and JIT checks passed on limb and [zombie](milestones/43-collections.md#amd64-verification). [Trace reductions and check scheduler fairness](docs/reductions.md). [Map, set and list APIs](docs/collections.md) and [validation commands](milestones/43-collections.md#validation). Run `./nervous -L lib -r examples/service_counts.nv main`. [First-class functions](docs/semantics.md#function-values) support [map, filter and fold](docs/collections.md#list-callbacks). Run `./nervous -L lib -r examples/callbacks.nv main`. Refresh Mac fixtures for comparison and function bytecode.

- **M42 in progress.** [Build the native macOS runner and ARM64 JIT](platform/darwin/README.md#arm64-jit). Both passed optimized and sanitizer checks. [Two matched runs](bench/runs/m42-jit/README.md) put warm Forest at 0.250 and 4.163 ms. The [follow-up](bench/runs/m42-probes/README.md) reduced prime-count checks from 6,927,433 to 258 on the first task. [Zombie](bench/runs/m42-probes/amd64/README.md) passed the unmodified ordinary and JIT-enabled suites and JIT checks. The [limb cleanup race](milestones/42-darwin.md#validation) is covered by the M43 bounded board check.

- **M41 grouped retirement.** [One checkpoint for eight clients](milestones/41-actor-services.md#grouped-retirement) survived a dropped reply and restarts on both hosts. The full limb suite and SSH regression passed. [Two LAN runs](bench/runs/m41-group/README.md) cut median retirement from 91.62 to 15.03 ms and improved throughput in 62 of 64 pairs.

- **M41 persistent RPC channels.** [Explicit channel reuse](docs/actor-services.md#persistent-rpc-channels) passed timeout, duplicate, disconnect and restart checks on limb and zombie. [Paired LAN samples](bench/runs/m41-channels/README.md) at depth eight rose from 349.2 to 695.6 adds/s, with busy retries down from 49 to zero. Use the original session API for older peers.

- **M41 independent requests.** [Four pending writes](milestones/41-actor-services.md#independent-writes) survived a TCP cut and restarts on limb and zombie. Two were already committed. Retrying all four left exactly four receipts. [Depth eight](bench/runs/m41-pipeline/README.md) reached 364.6 adds/s (4.25x). Depth four reached 235.9 without busy retries.

- **M41 long-lived client.** The [outbox actor](docs/actor-services.md#keeping-the-outbox-open) recovered pending operation `73:12` across restarts on limb and zombie. At 32 writes per retirement it won all ten [matched LAN pairs](bench/runs/m41-outbox/README.md) with a 12.0% median throughput gain. At 8 the result was inconclusive. The one-shot default is unchanged.

- **M41 batched retirement.** A [window of eight](bench/runs/m41-retirement/README.md) reached 76.2 adds/s against 40.2 at one. The default remains one. [Restart coverage](milestones/41-actor-services.md#batched-retirement) checks retries on either side of a retired prefix.

- **M41 receipt retirement.** The [LAN test](milestones/41-actor-services.md#receipt-retirement) compacted limb's outbox to 25 bytes and zombie's state to a 51-byte checkpoint. After both VMs restarted, zombie rejected retired operation `73:1` with value and version still 1. [When to compact](docs/actor-services.md#retiring-acknowledged-operations)

- **M41 durable client.** The [two-VM restart test](milestones/41-actor-services.md#restarting-both-vms) recovered pending operation `73:1` on limb and retried it against the restarted service on zombie. Value and version stayed at 1. [Client commands and outbox](docs/actor-services.md#a-durable-distributed-counter)

- **M41 durable RPC counter.** The [two-host test](milestones/41-actor-services.md#durable-counter-recovery) dropped a committed reply, replaced the backend on zombie and retried operation `17:1` from limb. The value and version stayed at 1 with one unchanged record. [Run the example](docs/actor-services.md#a-durable-distributed-counter)

- **M41 named-node RPC.** The limb suite and [limb-to-zombie SSH checks](milestones/41-actor-services.md#authenticated-named-node-rpc) passed. Use [node.call](docs/actor-services.md#named-node-calls) on an authenticated stream. One timeout covers lookup and reply. A dropped session ends the call with `'noconnection`.

- **M41 supervision on limb.** The full suite and focused checks passed. Run `./nervous -L lib -r examples/supervised_meter.nv main` and expect 42. [Restart budget and child protocol](docs/supervision.md)

- **M41 started on limb.** The ordinary suite passed. The [service checks](milestones/41-actor-services.md) also passed with forced inline and offloaded GC. Run `./nervous -L lib -r examples/meter.nv main` and expect 42. [Library guide](docs/actor-services.md)

- **M40 complete.** Limb and zombie passed both full suites and `mk jit-check`. With `nervous_loopjit=1` run `./nervous-jit -p 1 -s -r tests/jit/selector.nv pair_fair`. Expect 35840 on both hosts. Only ARM64 should record paired entries. [Usage](tools/jit/README.md#paired-register-calls) and [replay](bench/runs/m40-calls/README.md)

- **M39 complete.** Limb and zombie passed both full suites and `mk jit-check`. The ARM64 loop JIT now selects between native paths per actor. Leave child saving opt-in. Check `tests/jit/selector.nv` with `small` and `large` and expect 489216 and 27482112. The selector grant checks should report caches on limb and zero on zombie. [Usage](tools/jit/README.md#adaptive-path-selection) · [Two-host replay](bench/runs/m39-integrated/README.md)

- **M38 resumable children.** The ordinary and JIT-enabled suites and `mk jit-check` passed on both hosts. On limb use [the two switches](tools/jit/README.md#resumable-child-calls) and check for 616 first-iteration grants and a reply from `child_fair`. Zombie should report zero child saves. [Measurements and rerun commands](bench/runs/m38-child/README.md)

- **M38 shared code arena, limb and zombie.** The [loop and AVL compilers](tools/jit/README.md#shared-code-arena) now share a single segment on both architectures. Both hosts passed ordinary and JIT-enabled suites and `mk jit-check`. With M39 look for eight reserved lookups, eight lifetimes and successful `loops_first` and `avl_first` checks. [Forest timings and rerun commands](bench/runs/m38-arena6/README.md)

- **M38 native continuation, limb and zombie.** Both full suites and `mk jit-check` passed on each host. On limb check for 624 scheduled leaf pauses and a peer reply from `through_fair`. On zombie expect zero direct calls and productive frame entries. [Results and rerun commands](bench/runs/m38-continuation/README.md)

- **M38 collector, limb and zombie.** The shared collector includes managed heap growth and direct copies of validated three-word objects. Both hosts passed the full ordinary and JIT-enabled suites and `mk jit-check`. Run `mk tests && rc tests/memory/run.rc` for focused coverage. [Integration and validation](milestones/38-native-execution.md#three-word-forwarding)

- **M37, zombie.** The full suite and JIT checks passed. Forced direct calls still used AMD64 frame transitions. [Cold and warm results](bench/runs/m37-amd64/README.md)

- **M37, limb.** The [ARM64 direct-call path](tools/jit/README.md#direct-calls-on-arm64) is integrated into the opt-in loop JIT. The full suite and `mk jit-check` passed. Check `stats: JIT direct` on `through_fair` and Forest Part One. [Matched results and commands](bench/runs/m37-integrated/README.md)

- **M36, limb and zombie.** The opt-in JIT handles native constructors and hot calls with real VM frames. Check `through_fair` for a peer reply and positive JIT frame counters, and Sonar for native tail entries. [Call measurements](bench/runs/jit-frames/README.md) Run `mk jit-check` and look for positive JIT heap words in `heap_fair` with one scheduler. The `arm_fair` test exercises a third match arm and the pre-call checkpoint. [Forest profile and results](bench/runs/jit-match/README.md). Zombie passed the full suite and 221,648 grant boundaries. [AMD64 checks and timings](bench/runs/m36-amd64/README.md) [Scope and checks](milestones/36-native-allocation.md) · [Performance](bench/runs/jit-allocation/README.md)

- **Grid input, limb and zombie.** Recompile saved modules to use the local bulk cursor in `bytegrid.read`. Run the puzzle fixtures for shape errors, split CRLF and wide rows. [Measurements and reproduction](bench/runs/grid-bulk/README.md)

- **M35, limb and zombie.** Run `mk jit-check` on AMD64 or a fixed ARM64 kernel. Scheduled loops can resume after a budget exit and inline short integer comparisons. Both suites and the interleaved GC and grant checks passed. The float regression now requires an exact VM fault and checks that a monitored child can overflow without taking down its parent. [Scope and results](milestones/35-arm64-loop-jit.md)

- **M34, limb and zombie.** Zombie restarts the counter locally after VM death. Limb resumes the write whose reply was lost. The value remains 1. A corrupt journal exhausts the restart budget. [Commands and acceptance](milestones/34-local-service-restart.md)

- **Opt-in native loops, limb (arm64).** Build selected source or saved modules into `nervous-native`. Forest now resumes budget-limited pairs on the next slice. All 865,270 pairs ran natively on limb in 22.12 ms with exact reduction accounting. The regression covers a competing actor, a moving GC between slices and one-reduction grants. [Matched timings](bench/runs/native-loops/budget-resume/README.md) [Build and regression commands](tools/native/README.md)

- **M33, limb (arm64) and zombie (amd64).** Both native regression suites passed. The LAN regression verified reconnect from one running actor, rejection of retired keys, and shutdown of the per-connection workers behind a persistent listener. [Acceptance and reproduction](milestones/33-authenticated-streams.md) · [Listener manual](man/1/nvssh-accept)

- **M32, limb and zombie.** Each host verified a 10,000-element list sent to another local actor with forced collection. The regression covers order, scheduler progress, nesting and work limits. [M32 record and focused command](milestones/32-lists.md)

- **Day 4, limb (arm64).** The puzzle suite passed. Perilous Pier returned 16 for each published sample from source and saved bytecode. A four-line fixture returned 4 for independent lines and 2 for the joined barcode. [Example and commands](examples/README.md#2026-day-4--perilous-pier) · [Puzzle driver](tests/puzzles/run.rc)
- **M31, limb (arm64) and zombie (amd64).** Both native suites passed for the grid change and Foggy Forest. Both hosts ran the same traversal with flat and row-map storage. [Acceptance and benchmark evidence](milestones/31-grid-collections.md)

## Reproduce on limb

From the checkout, run the relevant commands in rc. The puzzle driver takes an absolute project root and creates a fresh results directory. Remove that directory after success, or keep it to inspect a failure.

```rc
cd /usr/dave/work/nervous
mk nervous && rc tests/puzzles/run.rc /usr/dave/work/nervous /tmp/nervous-puzzles-$pid && rm -r /tmp/nervous-puzzles-$pid
```

For the full ordinary suite run `mk tests && rc tests/run.rc`. For a runtime change, `rc tests/checkpoint.rc` builds the tree, runs the ordinary, forced inline-GC and forced offload-GC suites, and saves benchmark logs. Zombie queue jobs run the submitted revision. [Test guide](tests/README.md) · [Queue and worker setup](milestones/29-build-queue.md)

## Open work

The RPC counter checkpoints on every retirement. Measure that cost before choosing a larger bounded window for batching. Client numbers are assigned by agreement among trusted peers.

The [first and warm Mac tasks](bench/runs/m42-jit/README.md) exclude VM launch and module loading. The JIT remains single-scheduler. Any multicore design needs to address publication, actor migration and code lifetime. [M39 scope](milestones/39-native-path-selection.md)

Investigate the [small AMD64 fallback regressions](bench/runs/m39-integrated/README.md#amd64-fallback). The timed builds performed zero direct calls, so isolate shared executor and code layout costs. Also investigate the [M37](milestones/37-native-function-calls.md) AMD64 cold slowdown of roughly 1% on Forest and 0.6% on mixed spans. Consider limiting repeated speculation on long helpers before widening eligibility.

Direct TCP node sessions assume trusted peers. Use the M33 SSH endpoint for authenticated connections. Forwarding arbitrary PIDs, idle admission and sender assistance remain open. [Distribution](docs/distribution.md) · [Tasks](STATUS.md#task-ledger) · [Performance work](bench/README.md#current-performance-work)
