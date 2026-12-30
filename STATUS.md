# Nervous project status

## Current position

[M47 multicore JIT](milestones/47-multicore-jit.md) is in progress. Shared loop and AVL code passed on limb and zombie with two and four schedulers. [Paired scaling results](bench/runs/m47-zombie/shared/README.md) include GC, migration and wake measurements. The feature remains opt-in.

[Unordered hash maps](docs/collections.md#unordered-hash-maps) are available through `import hashmap;`. Normal tuple tracing and local message copying preserve historical versions. Both 9front architectures passed the [regressions](tests/process/hashmap.rc) and JIT checks. [Compare retained memory](bench/map-build/hamt-retention/README.md).

[M46 resident services](milestones/46-resident-jobs.md) passed the disconnect and paired build checks. [Paired builds](docs/jobs.md#paired-builds-from-limb) passed all 592 checks on each worker. The service handles one authenticated peer at a time.

[M45 durable jobs](milestones/45-durable-jobs.md) passed its recovery checks. Stable receipts, worker deadlines, recovery, reconciliation, bounded admission and compaction passed across two hosts. [Client and writer protocol](docs/jobs.md)

[M44 bounded services](milestones/44-bounded-services.md) passed its bounded service checks. The [local pool](docs/pool.md) passed overload, deadline and worker failure checks on both machines. [Four-scheduler measurements](bench/runs/m44-pool/README.md) cover normal load and saturated queues. [Remote admission](milestones/44-bounded-services.md#distributed-admission) passed over SSH. Zombie recovered all 36 places after a disconnect. [Two peers](milestones/44-bounded-services.md#per-peer-fairness) shared them 18 each and a lone peer filled the pool again. With all 36 jobs submitted by A, [B ran on its first turn](milestones/44-bounded-services.md#submitted-work) and all A jobs completed. [Worker deadlines](milestones/44-bounded-services.md#stuck-workers) restored all four workers after A blocked them and B received 44. With a [shared restart budget](milestones/44-bounded-services.md#restart-budgets), A exhausted two replacements. B received two queue rejections and three successful replies. With [per-client isolation](milestones/44-bounded-services.md#per-client-failure-isolation), B completed both queued jobs and new work while A was quarantined.

[M43 collections](milestones/43-collections.md) is complete. [Iteration, streaming folds and queues](milestones/43-collections.md#iteration-and-queues) passed on limb and zombie. [Callback measurements](bench/runs/m43-calls/README.md) cover register entry and guarded inlining on ARM64 and [AMD64](bench/runs/m43-calls/amd64-inline/README.md). The [library](docs/collections.md) now supports ordered maps and sets keyed by any term, list operations and a [service directory example](examples/service_counts.nv). [Function values](docs/semantics.md#function-values) support [list callbacks](examples/callbacks.nv).

[M42 native macOS runner](milestones/42-darwin.md) is in progress. The [interpreter](bench/runs/m42-darwin/README.md) and [opt-in ARM64 JIT](bench/runs/m42-jit/README.md) run saved bytecode on one scheduler and passed optimized and sanitizer checks. The [prime-count follow-up](bench/runs/m42-probes/README.md) avoids repeated checks for rejected sites. [AMD64 verification](bench/runs/m42-probes/amd64/README.md) covers the suites, prime-count and both Forest parts.

[M41 actor services](milestones/41-actor-services.md) is complete. Local calls and [one-for-one supervision](docs/supervision.md) passed on limb. [Authenticated named-node RPC](milestones/41-actor-services.md#authenticated-named-node-rpc) passed between limb and zombie. The [durable counter](milestones/41-actor-services.md#durable-counter-recovery) recovered a committed update across a dropped reply and restarts of both client and backend. [Receipt retirement](milestones/41-actor-services.md#receipt-retirement) bounded both logs and prevented replay after another restart. [Batched retirement](milestones/41-actor-services.md#batched-retirement) keeps one unresolved intent and bounds the number of live receipts. [Retire eight clients together](docs/actor-services.md#grouped-retirement), [reuse RPC channels](docs/actor-services.md#persistent-rpc-channels), [pipeline independent writes](bench/runs/m41-pipeline/README.md), [keep the outbox open](docs/actor-services.md#keeping-the-outbox-open), [write a server](docs/actor-services.md) and [run the meter](examples/meter.nv).

[M40 paired register calls](milestones/40-five-reports.md) is complete on limb and zombie. The opt-in ARM64 JIT can run two eligible calls and the moves between them in one block. [Five reports and mixed services](bench/runs/m40-calls/README.md)

[M39 native path selection](milestones/39-native-path-selection.md) is complete. ARM64 actors can select the direct loop or compiled chain using five optional history entries. Both hosts passed the ordinary and JIT-enabled suites and JIT checks. AMD64 keeps its frame path. [Two-host comparison](bench/runs/m39-integrated/README.md)

M38 is complete. [Resumable native children](milestones/38-native-execution.md#resumable-child-calls) are opt-in on ARM64. Both machines passed ordinary and JIT-enabled suites and JIT checks. [Curve, peer and AMD64 measurements](bench/runs/m38-child/README.md)

The [shared AMD64 code arena](milestones/38-native-execution.md#shared-amd64-code-arena) is integrated. Loop and AVL sites now share one segment on both supported JIT backends. Warm Forest on zombie with Part One first fell from 297.94 to 15.34 ms. [Matched runs and controls](bench/runs/m38-arena6/README.md)

[M38 native continuation](milestones/38-native-execution.md#native-continuation) is integrated in the opt-in, single-scheduler ARM64 loop JIT. Warm `through_fair` on limb fell from 45.54 to 33.25 us. Both hosts passed the ordinary and JIT-enabled suites and JIT checks. [Measurements and AMD64 fallback](bench/runs/m38-continuation/README.md)

[M38](milestones/38-native-execution.md) has integrated managed heap growth in the shared collector. Full regression suites and JIT checks passed on limb and zombie. The measured implementation reduced warm retained-list time by 26.61% on [limb](bench/runs/m38-armcheck/README.md) and 14.04% on [zombie](bench/runs/m38-6c/README.md). Direct three-word copies then saved [7.04% and 6.53%](bench/runs/m38-three/README.md) respectively. [Local messages](bench/runs/m38-mail/README.md) carrying lists of pairs also benefited.

[Batch relocation](bench/runs/m38-batch/README.md) now copies and adjusts live objects in one pass. Warm retained-list time fell another 6.77% on limb. Zombie saved 1.84% in the shared build. Low-survival churn on zombie and some messages on limb remain sensitive to executable layout.

[M37](milestones/37-native-function-calls.md) now links eligible ARM64 calls inside the opt-in loop JIT. The full suite and JIT checks passed on limb and zombie. [AMD64 fallback](bench/runs/m37-amd64/README.md) preserved answers and reductions with a small cold slowdown. On limb, warm Forest Part One saved 31%, mixed run-length encoding saved 11% and the call-heavy fixture halved its time. [Integrated measurements](bench/runs/m37-integrated/README.md) · [Usage and fallback](tools/jit/README.md#direct-calls-on-arm64)

M36 passed the full suite and JIT checks on limb and zombie. [AMD64 measurements](bench/runs/m36-amd64/README.md) The opt-in JIT now supports native tuple and list construction, direct loop entry after register and eligible tail calls, compiled caller continuations and [checked grid matches across arms](bench/runs/jit-match/README.md). [Call measurements](bench/runs/jit-frames/README.md) [Coverage and checks](milestones/36-native-allocation.md) · [Matched measurements](bench/runs/jit-allocation/README.md)

Grid input uses a [bulk line cursor](docs/collections.md#feeding-a-collection-from-input). The original actor reader remains available for interactive use. Forest Part One took a median 0.948 ms on limb and 2.285 ms on zombie with the opt-in JIT. [Forest with the new reader](bench/runs/grid-bulk/README.md)

M35 is an opt-in JIT on limb (ARM64) and zombie (AMD64). The single-scheduler launcher supports tagged values, checked grid reads, loop resumption and short integer comparison helpers. Forest Part Two took 6.55 ms on limb and 16.59 ms on zombie. Both backends matched 186,599 interpreter boundaries. [Scope, checks and timings](milestones/35-arm64-loop-jit.md)

M34 adds budgeted local service restart. Zombie can recover a crashed counter on the same address while limb retains and replays its pending update. [M34 acceptance](milestones/34-local-service-restart.md)

M33 is complete. The full native regression suite passed on limb (arm64) and zombie (amd64). One client VM on limb recovered from a TCP hangup by opening a new pinned SSH session and looking up both counters again. The LAN regression covers key rollover, retired-key rejection and reconnect to the same persistent listener on zombie. [M33 results](milestones/33-authenticated-streams.md)

M32 adds immutable lists, list patterns, and local actor delivery. [M32 acceptance](milestones/32-lists.md) · [Using lists](docs/collections.md#lists)

[Resume work](RESUME.md) · [Accepted technical baseline](docs/CURRENT-STATE.md) · [Historical checkpoints and journals](docs/history/README.md)

## Milestone ledger

00-07 and R1-R2 are complete; their [historical rows are archived](docs/history/STATUS-archive.md).

| Milestone | State | Dependencies | Outcome and evidence |
|---|---|---|---|
| 08 Memory | **complete** | R2, 05, 06 | none -- all tasks (T04a/b/p/e/c/r/d) accepted |
| 09 Binaries | **complete** | 04, 08 | none -- T01-T05 done; T05 results in `bench/README.md` |
| R3 Memory review | **complete** | 08, 09 | none -- six findings fixed with regressions; D080 |
| 10 Multicore | complete | R3, 05, 06, 08, 09 | R4 accepted the baseline. Later work moved ordinary actor delivery to the recipient shard. |
| R4 Multicore review | complete | 10 | Acceptance recorded in milestones/R4-multicore-review.md |
| 11 First-class fault reasons | complete | R4, D029 | D091 and guest acceptance recorded in milestones/11-fault-reasons.md |
| 12 Local process monitors | complete | M11 | D092 and guest acceptance recorded in milestones/12-local-monitors.md |
| 13 Atomic spawn and monitor | complete | M12 | D093 and guest acceptance recorded in milestones/13-atomic-spawn-monitor.md |
| 14 Monitor cancellation | complete | M12, M13 | D094 and guest acceptance in milestones/14-monitor-cancellation.md |
| 15 Message-based host I/O | complete | M09–M14 | D095–D097 and the guest checkpoint in `bench/runs/m15-final/` |
| 16 Source modules | complete | M15 | Static imports, exported functions, linked bytecode and external C drivers. [Module checkpoint](bench/runs/m16-final/summary.txt) and [actor-opened port checkpoint](bench/runs/open-port-verified/summary.txt) |
| 17 Driver services and strings | complete | M16 | D101–D103. [Guest checkpoint](bench/runs/m17-driver-services/summary.txt) |
| 18 Supervised TCP service | complete | M15–M17 | [Acceptance and wire protocol](milestones/18-supervised-tcp.md) |
| 19 Supervised driver deadlines | complete | M17–M18 | D104 and [guest acceptance](milestones/19-driver-deadlines.md) |
| 20 TCP frame deadlines | complete | M18–M19 | [Guest acceptance](milestones/20-frame-deadlines.md) |
| 21 TCP worker pool | complete | M15, M20 | [Guest acceptance](milestones/21-worker-pool.md) |
| 22 Persistent worker connections | complete | M21 | [Guest acceptance and LAN comparison](milestones/22-persistent-connections.md) |
| 23 Configurable worker pool | pool regressions and LAN recovery passed | M22 | [Guest and LAN acceptance](milestones/23-configurable-pool.md) |
| 24 Explicit distributed messaging | implemented, focused regressions passed | M15, M22 | [Mixed-architecture disconnect and restart](milestones/24-distributed-messaging.md) |
| 25 Shared node sessions | implemented and tested | M24 | [Bidirectional traffic and simultaneous dials](milestones/25-node-sessions.md) |
| 26 Per-host node mapper | implemented and tested | M25 | [Discovery, duplicate registration and restart](milestones/26-node-mapper.md) |
| 27 Remote process monitors | implemented and tested | M25–M26 | [Atomic discovery and monitor lifetime](milestones/27-process-monitors.md) |
| 28 Local supervision | implemented and tested | M27 | [Counter restart and remote observation](milestones/28-local-supervision.md) |
| 29 Build queue | complete | M28 | [Two-host build and regression results](milestones/29-build-queue.md) |
| 30 Interactive shell | complete | M29 | [Persistent actors and prompt rollback on both hosts](milestones/30-repl.md) |
| 31 Grid collections | complete | M30 | [Foggy Forest, flat grid reads and two-host validation](milestones/31-grid-collections.md) |
| 32 Immutable proper lists | complete | M31 | [Source, bytecode, local actor and two-host validation](milestones/32-lists.md) |
| 33 Authenticated node streams | complete | M25, M27 | [Hybrid SSH, peer identity and persistent listener deployment](milestones/33-authenticated-streams.md) |
| 34 Local service restart | complete | Guarded service ownership | [Automatic recovery and bounded startup failures](milestones/34-local-service-restart.md) |
| 35 Experimental loop JIT | complete | M34 | [Single-scheduler backends](milestones/35-arm64-loop-jit.md) |
| 36 Native allocation | complete | M35 | [Constructors and bulk input](milestones/36-native-allocation.md) |
| 37 Native function calls | complete | M36 | [Direct leaf and checked-grid calls](milestones/37-native-function-calls.md) |
| 38 Native execution | complete | M37 | [Collector, shared arenas and resumable calls](milestones/38-native-execution.md) |
| 39 Native path selection | complete | M38 | [Byte admission, per-actor selection and two-host validation](milestones/39-native-path-selection.md) |
| 40 Paired register calls | complete | M39 | [Profile, implementation and acceptance](milestones/40-five-reports.md) |
| 41 Actor services | complete | M40 | [Local calls, supervision, named-node RPC and durable retries](milestones/41-actor-services.md) |
| 42 Native macOS runner | in progress | M41 | [Build, validation and limits](milestones/42-darwin.md) |
| 43 Collections | complete | M32 | [Library APIs and regression coverage](milestones/43-collections.md) |
| 44 Bounded services | acceptance passed | M41, M43 | [Local and remote worker admission](milestones/44-bounded-services.md) |
| 45 Durable jobs | acceptance passed | M41, M44 | [Recovering submissions and interrupted workers](milestones/45-durable-jobs.md) |
| 46 Resident job services | complete | M33, M45 | [Separate connection and writer lifetimes](milestones/46-resident-jobs.md) |
| 47 Multicore JIT | in progress | M35, M38, M39 | [Shared code on limb and zombie](milestones/47-multicore-jit.md) |

## Task ledger

| Task | Milestone / role | State | Dependencies | Write set and objective |
|---|---|---|---|---|
| Shared callbacks | M47 / coordinator | passed on limb and zombie | Two guarded callbacks per shared loop | [Mixed services, warmup order and peer latency](bench/runs/m47-callbacks/README.md) |
| Shared JIT | M47 / coordinator | passed on limb and zombie | ARM64 and AMD64 JIT, scheduler shards | [Publication, migration and fixed-work scaling](milestones/47-multicore-jit.md) |
| Resident writer | M46 / coordinator | passed on limb and zombie | Authenticated streams and M45 | [Queue progress between sessions](milestones/46-resident-jobs.md), [LAN record](bench/runs/m46-jobs/resident.txt) |
| Durable worker deadlines | M45 / coordinator | passed on limb and zombie | D109 and durable retry policy | [Execution deadlines](docs/jobs.md#worker-deadlines), [LAN evidence](bench/runs/m45-jobs/deadlines.txt) |
| Bounded durable queues | M45 / coordinator | passed on limb and zombie | Reconciliation and persistent receipts | [Compaction](docs/jobs.md#queue-limits-and-compaction), [LAN evidence](bench/runs/m45-jobs/queue.txt) |
| Job reconciliation | M45 / coordinator | passed on limb and zombie | Interrupted workers and target evidence | [Resolver protocol](docs/jobs.md#reconciling-uncertain-jobs), [LAN evidence](bench/runs/m45-jobs/reconciliation.txt) |
| Interrupted workers | M45 / coordinator | passed on limb and zombie | Durable job admission and M44 pool | [Retry policy](docs/jobs.md#running-jobs), [LAN evidence](bench/runs/m45-jobs/interrupted.txt) |
| Durable job admission | M45 / coordinator | passed on limb and zombie | Named RPC and durable client intent | [Stable receipts](docs/jobs.md), [LAN evidence](bench/runs/m45-jobs/acceptance.txt) |
| Per-client isolation | M44 / coordinator | passed on limb and zombie | Restart budgets and peer labels | [Quarantine](docs/pool.md#per-client-failure-isolation), [LAN results](bench/runs/m44-pool/isolation.txt) |
| Worker restart budgets | M44 / coordinator | passed on limb and zombie | Worker deadlines and supervision | [Policy](docs/pool.md#restart-budgets), [LAN results](bench/runs/m44-pool/restart-budget.txt) |
| Worker deadlines | M44 / coordinator | passed on limb and zombie | D109 and submitted jobs | [Execution limit and recovery](docs/pool.md#worker-deadlines) |
| Submitted jobs | M44 / coordinator | passed on limb and zombie | Distributed admission | [Bounded waits and round robin](docs/pool.md#scheduling-submitted-jobs) |
| Distributed admission | M44 / coordinator | passed on limb and zombie | Named streams and local pool | [Leases, fairness and reuse](docs/pool.md#distributed-admission) |
| Bounded local workers | M44 / coordinator | passed on limb and zombie | Actor services, FIFO and callbacks | [Admission and recovery](docs/pool.md), [measurements](bench/runs/m44-pool/README.md) |
| Callback execution | M43 / coordinator | passed on limb and zombie | M43 functions | [Register entry and guarded inlining](milestones/43-collections.md#callback-execution) |
| Iteration and queues | M43 / coordinator | passed on limb and zombie | M43 functions | [Library and application measurements](bench/runs/m43-library/README.md) |
| First-class functions | M43 / coordinator | passed on limb and zombie | M43 collections | [Captures, indirect calls, map, filter and fold](milestones/43-collections.md#function-values) |
| General collections | M43 / coordinator | passed on limb and zombie | M32 lists | [Term comparison, maps, sets and list operations](milestones/43-collections.md) |
| Durable counter | M41 / coordinator | passed between limb and zombie | named-node RPC and counter journal | [Recover pending writes](milestones/41-actor-services.md#restarting-both-vms) and [reject retired IDs](milestones/41-actor-services.md#receipt-retirement) |
| Named-node RPC | M41 / coordinator | passed on limb and zombie over SSH | M33 streams | [Call, timeout and reconnect](docs/actor-services.md#named-node-calls) |
| One-for-one supervision | M41 / coordinator | passed on limb | monitored spawn and readiness | [Child restart and shutdown](docs/supervision.md) |
| Local service calls | M41 / coordinator | passed on limb | monitored spawn | [Timeouts, actor failures, late replies](docs/actor-services.md) |
| paired calls | M40 / coordinator | passed on both hosts | M39 | [Grant, moving GC, peer and service checks](bench/runs/m40-calls/README.md) |
| native path selection | M39 / coordinator | done | M38 | [Five-entry ARM64 selector](tools/jit/README.md#adaptive-path-selection), [byte admission](bench/runs/m39-admit/README.md) and [two-host results](bench/runs/m39-integrated/README.md) |
| irregular calls and defaults | M38 / coordinator | done | resumable child calls | [Keep child saving opt-in after the irregular and service runs on limb](bench/runs/m38-irregular-child/README.md) |
| resumable child calls | M38 / coordinator | done | ARM64 native continuation | [Save a charged child or return across a yield](tools/jit/README.md#resumable-child-calls) |
| shared AMD64 code arena | M38 / coordinator | done | shared ARM64 code arena | [Pack variable-length code in one segment](tools/jit/README.md#shared-code-arena) and check mixed execution, failure and release. |
| ARM64 native continuation | M38 / coordinator | done | shared ARM64 code arena | [Retry direct leaves from a committed caller header](tools/jit/README.md#native-continuation) and check GC, scheduling and fallback. |
| shared ARM64 code arena | M38 / coordinator | done | M37 | [Pack loop and AVL code in one segment](tools/jit/README.md#shared-code-arena) and test failures, lifetime and mixed execution. |
| managed heap growth | M38 / coordinator | done | M37 | Relocate completed trials in `lib/gc.c` and cover sharing, capacity, failure and retry in [tests/memory](tests/memory/README.md#managed-heap-growth). |
| batch relocation | M38 / coordinator | done | three-word copying | [Copy and adjust in one pass](bench/runs/m38-batch/README.md). Ordinary and JIT-enabled suites and JIT checks passed on arm64 and amd64. |
| three-word copying | M38 / coordinator | done | managed heap growth | Keep validation and memmove for other sizes. [Message checks](bench/runs/m38-mail/README.md) |
| native-budget-resume | Runtime performance / coordinator | done | native-loops | Resume verified iterations across scheduler slices with exact reduction accounting. [Limb results and fairness checks](bench/runs/native-loops/budget-resume/README.md) |
| native-loops | Runtime performance / coordinator | done | divisor-pairs | Opt-in native build, verified image registration, source and saved-module runs on limb. [Build and verification](tools/native/README.md) |
| divisor-pairs | Runtime performance / coordinator | done | quantum-reentry | Batch two trial divisors when parity rules out one remainder match. Verify scheduler and register state in the search oracle. [Two-host prime-count measurements](bench/runs/divisor-pairs/README.md) |
| quantum-reentry | Runtime performance / coordinator | done | tuple-projection | Resume verified counted-loop functions at the saved PC, check scheduler and GC state across yields in `tests/process/exectest.c`, and record [two-host timings](bench/runs/quantum-reentry/README.md). |
| tuple-projection | Compiler performance / coordinator | done | None | Directly bind fresh tuple fields in `lib/patbc.c`, cover the generated instructions and matching behavior in `tests/pattern/` and `tests/run.rc`, and record [matched compiler measurements](bench/runs/tuple-projection/README.md). |

Current measurement questions and deferred language proposals have dedicated records. [Performance work](bench/README.md#current-performance-work) · [Open questions](docs/questions.md)

T04q’s two proposed optimizations landed in later work. Arithmetic reuses the result checked during reservation, and function constants cache their resolved targets at module setup. The original optional assignment remains in the [checkpoint journal](docs/history/STATUS-journal.md#t04q-duplicate-interpreter-work-planned-optional-deferred-not-a-t04c-dependency). [Arithmetic measurements](bench/runs/arith-preflight/limb.txt) · [Call-target measurements](bench/runs/call-targets/limb.txt)

## Current implementation map

| Area | Implementation |
|---|---|
| Language and bytecode | `lib/lex.c`, `lib/parse.c`, `lib/compile.c`, `lib/verify.c`, `lib/bcread.c` |
| Launcher, modules and REPL | `cmd/nervous/main.c`, `cmd/nervous/modules.c`, `cmd/nervous/repl.c` |
| Function values | `lib/compile.c`, `lib/exec.c`, `lib/value.c`, `lib/gc.c`, [semantics](docs/semantics.md#function-values) |
| Streaming and priority queues | `lib/lines.nv`, `lib/fifo.nv`, `lib/heap.nv`, [API](docs/collections.md#folding-lines) |
| Ordered collections | `lib/maps.nv`, `lib/sets.nv`, `lib/lists.nv`, [API](docs/collections.md) |
| One-for-one supervision | `lib/supervisor.nv`, [two meters](examples/supervised_meter.nv), [journaled counter](examples/supervised_counter.nv) |
| Durable counter | `lib/counterclient.nv`, `lib/counterservice.nv`, `lib/counterstate.nv`, [RPC example](examples/durable_counter.nv) |
| Named-node calls | `lib/node.nv`, `lib/node_session.nv`, [two-host test](tests/io/hybrid-peer/lan.rc) |
| Local calls and service events | `lib/rpc.nv`, `lib/server.nv`, [meter](examples/meter.nv) |
| Local service restart and ownership | `cmd/nervous/restart.c`, `cmd/nervous/owner.c`, [operator manual](man/1/nvrestart) |
| Terms, execution and collection | `lib/value.c`, `lib/exec.c`, `lib/pattern.c`, `lib/gc.c` |
| Process ownership, deadlines and scheduling | `lib/process.c`, `lib/sched.c`, `include/nvproc.h`, `include/nvsched.h` |
| Message I/O, drivers and node sessions | `lib/io.nv`, `lib/port.c`, `lib/port.nv`, `lib/tcp.nv`, `lib/node_session.nv` |
| Acceptance and measurements | [Regression guide](tests/README.md), [benchmarks](bench/README.md) |
