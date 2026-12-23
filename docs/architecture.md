# Nervous Architecture

A high-level map of how the pieces fit together, with pointers to the decisions that settle each part. This file summarizes; it does not decide. `docs/semantics.md` is the normative language contract, `docs/decisions.md` the normative design record, and `STATUS.md`'s "Current implementation map" the file-level map of the source. On any conflict those win.

## System Overview

Nervous is a portable 64-bit register-based abstract machine with Erlang/BEAM-inspired lightweight processes, asynchronous message passing, selective pattern matching, and process-local garbage collection. `nervous -p N` runs N schedulers, each a Plan 9 proc created with `rfork(RFPROC|RFMEM)` and sharing the runtime's memory (D070, D081-D089); the default is one, which is the same code with N=1 (D087). The same `rfork` is used for optional off-process garbage collection (D068, D074).

Everything that crosses between schedulers is in shared memory: the process table, run queues, mailboxes and the message fragments in them, the atom table, and the idle semaphores. A send from a process on one scheduler to a process owned by another allocates the fragment with `malloc` (shared), appends it under the verified recipient shard on the ordinary actor path, and `semrelease`s the owner if it is asleep; the receiver reads the fragment in place. Only proc stacks are private, which is why every structure another proc touches is malloc'd, never a stack local (D074, D087).

### Key Components

| Component | Responsibility | Source |
|-----------|----------------|--------|
| **Frontend** | Lexer, parser, AST, AST printer, canonical formatter, previous-syntax (`-F`) converter | `lib/lex.c`, `lib/parse.c`, `lib/ast.c`, `lib/format.c` |
| **Compiler** | AST to symbolic bytecode, including clause, guard, pattern and binary lowering | `lib/compile.c`, `lib/patcompile.c`, `lib/patbc.c` |
| **Bytecode** | "Symbolic Bytecode v0" text format, reader, writer, verifier (`docs/bytecode.md`) | `lib/bytecode.c`, `lib/bcread.c`, `lib/verify.c` |
| **Interpreter** | Register VM with instruction-boundary heap reservation | `lib/exec.c`, `lib/vm.c` |
| **Runtime** | Tagged terms, heaps, fragments, pattern matcher, process table, mailboxes | `lib/value.c`, `lib/alloc.c`, `lib/pattern.c`, `lib/process.c` |
| **Collector** | Per-process Cheney copier, inline or off-process | `lib/gc.c`, `lib/sched.c` |
| **Scheduler** | N scheduler procs with owner-local shards and an all-shard structural gate; per-owner FIFO and indexed deadline queues, stealing, idle/wake protocol, termination, collection triggers, host callbacks (`print`, `eprint`, process intrinsics) | `lib/sched.c`, `lib/process.c` |
| **Source linker** | Resolves imports and exported names, includes each module once in the bytecode | `cmd/nervous/modules.c` |
| **Message I/O** | Local device PIDs, file handles, TCP and framed port calls. Scheduler zero publishes helper completions. A port supervisor collects the direct driver’s wait status for the opener. | `lib/sched.c`, `lib/port.c`, `lib/io.nv`, `lib/tcp.nv`, `lib/port.nv` |
| **Driver service** | Stable client PID, one request in flight, bounded replacement and generation-specific events | `lib/port_service.nv`, `lib/port.nv` |
| **CLI** | `nervous(1)`: interactive actor shell (`-i`), format, compile, run from source (`-r`) or saved bytecode (`-X`) | `cmd/nervous/main.c`, `man/1/nervous` |

### Data Flow

1. **Source** -> frontend (parse, format) -> AST
2. **AST** -> compiler -> symbolic bytecode -> verifier
3. **Bytecode** -> interpreter -> terms
4. **Interpreter** <-> scheduler (dispatch, yield, receive wait, collection request)
5. **Interpreter** <-> host callbacks (I/O, process intrinsics; D043, D053)

## Design Principles

1. **Patterns are fundamental.** Clause dispatch, `match`, `receive`, and binary decoding all use one exact, transactional matcher (D001, D003).
2. **Single-assignment variables.** A variable binds once; a bound variable in a pattern tests equality (D002).
3. **Exact matching.** Tuples and binaries match exactly unless a remainder is bound explicitly. Maps, when they exist, will match named keys by presence (D001).
4. **Asynchronous messaging.** Send never blocks; selective receive scans the mailbox oldest-first (D035).
5. **Process-local heaps.** No pointer crosses from one heap into another, so each heap is collected independently (D008, D063, D064).
6. **Portable bytecode.** The instruction set exposes no host C structs, pointers, or Plan 9 descriptors (D010).
7. **Simple synchronization.** Semaphores (`semacquire`/`semrelease`) for scheduler wakeup (D011, D085), a spinlock `Lock` for one-word heap-owner transitions (D074), and owner-local `QLock` shards for local scheduling/receive/GC, with a machine gate plus all shards for structural operations and send fallbacks. Runtime locks are released across interpretation. Further narrowing or lock-free structures require measurement and a routing/lifetime proof; see `sharding.md`.

## Term Representation (D061, D062, D076)

A term is one 64-bit word with a low-bit tag:

- **Immediate:** small integers, atoms (index into an append-only interned table), and PIDs (slot and generation).
- **Boxed:** a pointer to a header word (kind and length) and a body. Boxed kinds include tuples, lists, functions with captured terms, Refs, boxed 64-bit integers, finite binary64 floats and binaries.

Terms are immutable, so copying a term inside a process copies one word. Equality is structural and type-sensitive (D028). Deep copies happen only at process boundaries: send, spawn arguments, and results or exit reasons handed to the host (D064).

## Scheduler (D041, D046, D050, D059, D074, D081-D089)

A [reduction](reductions.md) measures VM work. The 9front launcher gives
a running actor a quantum of 1,000 reductions. `step` counts a dispatch
and calls `nvexecrun` with that budget. The change in the actor's
reduction counter is added to the scheduler total. Yield, collection,
waiting and termination can all end a dispatch. [Worked example](reductions.md#count-a-real-call)

- **Machine and schedulers.** `NvScheduler` is the shared machine (runtime, module, host table, clock, I/O, the global lock, idle mask, root tracking) and `NvSched` is one scheduler proc's state (run queue, semaphore, GC bookkeeping, D088 counters). `nvschedstep` is the N=1 facade the deterministic tests drive; `nvmachinerun` forks `sched[1..N-1]` and runs the same `step` in every proc (D087).
- **Ownership.** Every process has an owner scheduler, set at spawn to the spawner's and changed only by a steal. A wake from another scheduler enqueues on the owner's queue and kicks the owner; it never migrates the process. An idle scheduler steals the head of the most loaded other queue, but only from a backlog of `NvStealmin` (2) or more -- a lone runnable is run by its owner (D083).
- **Wake deferral.** A receive marks its process `waiting` a few instructions before the quantum ends. A sender on another scheduler that sees `waiting` while the process is still on a CPU (`NvProcess.oncpu`) records `pendingwake` instead of enqueueing; the owner performs the enqueue at quantum end (`nvprocoffcpu`). This is the RUNNING/ACTIVE split BEAM uses, in two ints (D081, M10-T01).
- **Runtime locking.** Local dispatch/receive/timers/GC use the owner's shard. Ordinary actor sends hold the verified recipient shard. Structural operations and send fallbacks take the machine gate then all shards ascending, release reverse. Never upgrade a held local shard. No runtime lock across interpretation, blocking waits, rfork or a collection body. N=1 skips locking unless forced; sharded=0 provides the single-global-lock diagnostic control. This does not guarantee unchanged N=1 performance; see `../bench/T02-results.md`.
- **FIFO run queues,** one per scheduler. Dispatch takes the head of its own queue, and every transition into `runnable` appends at the owner's tail (D059, D083).
- **Process states:** `runnable`, `running`, `waiting`, `exited`, `retired` (D041).
- **Idle and termination.** Before sleeping a scheduler rechecks its own queue, tries to steal and sets its idle bit. It waits with `semacquire`. Incoming work, the deadline helper and collector completion can wake it with `semrelease`. The scheduler whose idle transition makes every scheduler idle with nothing runnable, no collector outstanding, no deadline armed and no pending native I/O or driver exit to deliver declares deadlock; `nlive == 0` declares completion (D085).
- **Deadlines (D084, accepted T02).** Absolute receive deadlines live in process slots; an indexed min-heap on each runtime-owned NvRunq holds its armed waiting processes. Expiry is checked before every dispatch, not only at idle. Wake removes the index, retains the deadline for message-first rescan; a later wait indexes the current owner. Idle sleeps to the heap minimum, termination checks heap emptiness. Runtime maxduration is authoritative. This guarantees scheduling-boundary eligibility, not hard wall-time execution of a timeout body.
- **Output** takes a separate `iolock` per line and is never held with the runtime lock (D086).
- **Off-process collection.** A heap at or above the `gcoffload` threshold is collected by a forked proc while other processes run. The scheduler skips that process until it folds the completion. The default threshold is 0, which means never (D074, D075).

## Garbage Collection (D063-D069, D072, D074, D075)

- **Algorithm:** breadth-first Cheney copy. The to-space is sized from live data plus the pending need (D069).
- **Collection points.** Allocating instructions reserve their words before they execute. A failed reservation yields `NvCollect` to the scheduler, so the interpreter never collects mid-instruction (D067, D072).
- **Roots:** the active registers of the process's frame stack, and nothing else (D063, D065, D069).
- **Message fragments.** A send copies the message once into a fragment owned by the receiver's mailbox. `recvtake` adopts the fragment onto the receiver's heap, and the next collection merges it (D064).
- **Accounting.** `maxheap`, `maxmessage`, and `maxmailbox` are word counts, checked exactly (D066).
- **Off-process collection:** see Scheduler above. Stress mode `-G` forces a collection at every reservation (D069).

## Binaries (D076-D079)

Quoted strings lower to binary construction and exact matching. Binaries are boxed, self-contained byte strings. They are never views or slices.

- **Segments:**
  - `v:W[/signed|/unsigned][/big|/little]`: an integer segment. `W` is a literal 8, 16, 32, or 64 (D078).
  - `v:size/binary`: a sized binary segment; `size` is a byte count.
  - `v/binary`: an unsized binary segment. In a pattern it must be last and binds the remainder.
- **Matching** runs left to right with no backtracking, and a trailing byte is a mismatch. Bad sizes or shapes in matched data are mismatches, not faults (D077).
- **Construction** evaluates all segment operands left to right, then builds the result by appending segments. Construction errors fault with `badarith`, `overflow`, or `bad_binary` (D077, D079).
- **Size** is bounded by the process heap word budget, and binary opcodes are banned in guards (D079).

## Distributed messaging

M25 and M26 share one bidirectional connection between a pair of named nodes. A per-host mapper locates the node, and its registry resolves service names to monitored actor proxies. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)

The source library gives each explicitly connected export a local proxy actor with independent read and write handles. Its monitor reports peer termination or loss of contact. Each export has a fresh 128-bit identity. [M24 lifecycle and wire format](../milestones/24-distributed-messaging.md)

## Not Yet Implemented

- **Idle admission.** The prototype improves large-burst throughput but increases p95 wake latency. [Burst results](../bench/runs/idle-bursts/README.md)
- **Map literals, records and `@` whole-value binding.** D020 reserves the map delimiter `#{...}`.
- **Links and catch.** A fault ends its process. A registered local watcher receives a D092 notification.
- **Hot code replacement and package versioning.** Source modules are resolved at compile time (D098).
- **Bignums.** Out-of-range 64-bit arithmetic faults `overflow` (D007). Bignum promotion is kept compatible for later.
- **Forwarding arbitrary PID values** and a compact binary bytecode encoding.
- **Static analysis** (optional and future).

## Portability

The 9front scheduler uses `rfork`, semaphores and `Lock`/`QLock`. The
[macOS runner](../platform/darwin/README.md) shares the executor and
its reduction rules and runs saved bytecode on one scheduler.

The supervised TCP example combines the TCP file service and a stable driver-service PID. The listener pins each accepted conversation until a monitored handler opens its data file. [M18 ownership and shutdown](../milestones/18-supervised-tcp.md)

The M19 supervisor enforces optional dispatch deadlines in the source library using selective receive, a generation monitor and native port owner cleanup. [Driver deadline lifecycle](../milestones/19-driver-deadlines.md)

The TCP server accepts an additional whole-frame timeout after the driver timeout. Each handler starts a fresh wait when ready for its next header. [TCP frame deadlines](../milestones/20-frame-deadlines.md)
