# Accepted technical baseline

## Language and execution

[M38](../milestones/38-native-execution.md#shared-amd64-code-arena) gives the opt-in ARM64 and AMD64 loop and AVL JITs one [shared executable segment](../tools/jit/README.md#shared-code-arena) on a single scheduler. The first publication reserves 96 KiB on ARM64 or 388 KiB on AMD64, including its leading page. Both support up to 16 loop sites and eight AVL sites. Published addresses stay stable through partial releases. The backoff experiments remain separate.

On ARM64, [native continuation](../tools/jit/README.md#native-continuation) lets an actor yield at a completed caller iteration when a direct leaf or the caller's result construction runs short of reductions. The next turn retries the unfinished iteration from VM roots. With no completed iteration, ordinary dispatch makes progress by default. [Resumable child calls](../tools/jit/README.md#resumable-child-calls) let `nervous_child=1` save an eligible incomplete direct leaf or its returned value in GC-visible frames for the next turn. The switch requires the single-scheduler ARM64 loop JIT and direct calls. AMD64 keeps its frame path. The quantum remains 1,000. [Results on both architectures](../bench/runs/m38-continuation/README.md)

[M37](../milestones/37-native-function-calls.md) enables one direct native call edge in the opt-in ARM64 loop JIT. The child may contain inlined checked grid reads. The caller commits the returned value, heap words and charge together at recurrence. On fallback the ordinary frame and GC paths remain available. AMD64 keeps its existing frame transitions. [Fallback checks on zombie](../bench/runs/m37-amd64/README.md) [Usage](../tools/jit/README.md#direct-calls-on-arm64) · [Results on limb](../bench/runs/m37-integrated/README.md)

[M36](../milestones/36-native-allocation.md) adds checked tuple and list construction to standalone compiled loops. A checked grid result can survive subsequent pattern arms. Generated code can commit a full caller frame immediately before a call as well as at a loop boundary. [Forest comparison](../bench/runs/jit-match/README.md) Collection and heap growth remain in the executor. Hot register calls can enter a compiled callee, return to a normal VM frame and execute a compiled continuation through the next loop backedge. A matching tail-call unpack can enter a previously compiled loop. [Call measurements on limb](../bench/runs/jit-frames/README.md)

The library's `bytegrid.read(input)` drains a local `lines.bulk` cursor in the caller with 4 KiB refills. Existing reader actors keep 256-byte refills and their cancellation protocol. Recompile saved programs to pick up the library change. [Input contracts](collections.md#feeding-a-collection-from-input) · [Forest on limb](../bench/runs/grid-bulk/README.md) · [M36 and bulk input on zombie](../bench/runs/m36-amd64/README.md)

The experimental ARM64 and AMD64 launcher can compile hot loops over tagged values, lists, tuples and binaries on one scheduler. It supports checked grid reads, short comparison helpers and up to three directly connected loop frames. A standalone loop can yield at a completed iteration and resume natively. Enable it with `nervous_loopjit=1` after `mk jit`. [Kernel requirement and usage](../tools/jit/README.md) · [M35 measurements](../milestones/35-arm64-loop-jit.md)

The compiler turns chained `and` guards into short-circuit branches and recognizes a discarded prefix followed by a single byte and a discarded tail. The executor reads that byte with one bounds-checked instruction. [Bytecode contract](bytecode.md) · [Grid measurements on limb](../bench/runs/byte-lookup/README.md)

The compiler emits readable, verified register bytecode. Calls can pass arguments in registers. Fast dispatch resumes after a register call or a non-root return with the remaining scheduler quantum. After a scheduler yield, a verified counted-loop function can also resume fast dispatch at its saved PC. Counted loops and early exits preserve scheduler accounting. Divisor searches can use one remainder operation for a pair of indices when parity excludes the even divisor. Checked integers and finite binary64 values work in compiled modules, mailboxes and the REPL. [Language semantics](semantics.md) · [Executor contract](bytecode.md) · [Frame re-entry validation](../bench/runs/register-calls/reentry/default-validation.txt) · [Scheduler re-entry validation](../bench/runs/quantum-reentry/README.md) · [Divisor-search measurements](../bench/runs/divisor-pairs/README.md)

## Processes and scheduling

[M38](../milestones/38-native-execution.md) integrates managed heap growth in the shared collector. When a completed copy needs more space, the collector can move its live data once and adjust tuple and list pointers. Allocation failure can still fall back to a larger copying trial. After validation, forwarding copies objects of exactly three words (including the header) with three assignments. Forwarding uses memmove for other sizes. During [batch relocation](../bench/runs/m38-batch/README.md), the collector adjusts tuple and list fields as it copies them. It can copy adjacent opaque objects together without treating their contents as pointers. Heap budgets, collection triggers, scheduling and bytecode are unchanged. This works with the interpreter and the optional JIT. [Memory regressions](../tests/memory/README.md#managed-heap-growth)

A process has one owner. Local scheduling and receive use owner shards. A cross-owner send checks ownership and PID generation under the recipient shard. Collectors and timer helpers wake a parked scheduler on its work semaphore. Runnable schedulers also check deadlines while dispatching. R4 records the wakeup, drain and join protocol and its multi-scheduler checks. [Lock map](sharding.md) · [R4 acceptance](../milestones/R4-multicore-review.md) · [Timer-service measurements](../bench/runs/wake-steal/counter/timer-service/default/README.md)

## Services and distribution

A local operator can use `nvrestart` to restart a guarded service after failure. It waits for command exit and enforces a rolling restart budget. The durable counter can reuse its address and journal across generations. [M34 recovery checks](../milestones/34-local-service-restart.md)

Actor monitors, static source modules, message-based file and TCP I/O, and supervised external drivers support local services. Named nodes share TCP sessions and expose registered actors through monitored proxies. The build queue uses these facilities to dispatch isolated jobs. [Distribution](distribution.md) · [9P services](ninep.md) · [Queue acceptance](../milestones/29-build-queue.md)

Named peers can also use `node.stream` over pinned SSH. On zombie, one persistent `aux/listen1` starts a receiver for each incoming connection. The receiver starts a Nervous backend after authentication. A disconnect invalidates proxies from that session. The client can stay running, open a fresh stream and look up the services again. [M33 acceptance](../milestones/33-authenticated-streams.md) · [Receiver manual](../man/1/nvssh-accept)

## Collections and examples

M32 implements proper lists and list patterns in the language, REPL and symbolic bytecode. M31 introduced flat byte grids. [List acceptance](../milestones/32-lists.md) Loaded byte grids use one immutable row-major binary. Incrementally built grids share rows through an integer map. The API and traversal results agree across representations. The native suites passed on limb (arm64) and zombie (amd64). [Collection contracts](collections.md) · [M31 acceptance](../milestones/31-grid-collections.md)

Both published Perilous Pier samples passed the puzzle suite on limb from source and saved bytecode. [Day 4 example](../examples/README.md#2026-day-4--perilous-pier)

[Validation commands and open work](../RESUME.md) · [Implementation map](../STATUS.md#current-implementation-map)
