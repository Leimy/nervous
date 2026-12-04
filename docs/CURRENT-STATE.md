# Current State

Register calls pass arguments in registers. After a register call or a non-root return, ordinary execution resumes in the fast interpreter with the remaining scheduler quantum. Verified recursive backedges can still enter a batched loop. [Executor contract](bytecode.md) · [Two-host validation](../bench/runs/register-calls/reentry/default-validation.txt)

The actor-backed line reader and the puzzle examples available at that checkpoint passed the aggregate regression suite on limb (arm64) and zombie (amd64). Dusty Shed and both parts of Fulminating Farmland run from source and saved bytecode. The amd64 checkpoint also exercised the 16 KiB buffered line from saved bytecode under forced GC. [Puzzle commands](../examples/README.md#puzzle-input-and-collections)

Both published Perilous Pier samples passed the puzzle suite on limb (arm64) from source and saved bytecode. [Day 4 commands](../examples/README.md#2026-day-4--perilous-pier)

The compiler retains immediate integer literals used in equality conditions on a recursive loop path. The prime-count median fell from 185 to 169 ms on limb and from 410 to 370 ms on zombie. Native Erlang on the Mac took 27.13 ms in the same measurement session. [Paired timings, variability and reproduction](../bench/runs/prime-counted-loops/condition-constants/README.md)

Advent of Code 2026 Day 1 (Dusty Shed) passed both sample parts on limb from source and saved bytecode, printing `Part 1: 186276` and `Part 2: 193050` with `-I -O`. The solution uses buffered lines, signed decimal parsing, and an immutable integer-keyed map. [Run Day 1](../examples/README.md#2026-day-1--dusty-shed) · [Collection APIs](collections.md)

The latest numbered milestone is M30. The REPL keeps bindings, actors and the mailbox across prompts. Finite binary64 terms now work in source, saved bytecode and the distributed codec. Limb and zombie passed the aggregate suite, and zombie executed the float fixture compiled on limb. [Interactive shell](../milestones/30-repl.md) · [Numeric semantics](semantics.md#floating-point)

M15–M23 added message I/O, C drivers, supervised TCP services and a recoverable worker pool. M24–M28 added remote actors, shared node connections, discovery, monitors and local supervision. M29 uses the build queue to run tests and isolated system rebuilds. The early M23 checkpoint stopped in the M20 frame-expiry test. The M29 two-host verification records the repaired probe and its negative control. [Milestone ledger](../STATUS.md#milestone-ledger) · [Frame-expiry verification](../milestones/29-build-queue.md#whole-frame-expiry-follow-up-2026-11-28)

The current runtime resolves call targets at module setup, reuses registers for direct self-tail calls and delivers ordinary actor messages under the destination shard. Open measurements concern integer arithmetic after float support and the time between runnable enqueue and first dispatch. [Benchmark guide](../bench/README.md#current-performance-work)

Actor deadlines now wake parked schedulers through a per-owner timer helper. The machine checks deadlines directly while it has runnable actors. [Scheduler protocol](sharding.md) · [Limb acceptance and performance](../bench/runs/wake-steal/counter/timer-service/default/README.md)

## M10 and the R4 review

Milestones 00–09 and R1–R3 are complete. M10 has segmented process storage,
per-scheduler queues, shared-memory scheduler procs, per-owner deadline
heaps and the first lock split. Local dispatch, receive and GC use the
owner shard. M10 originally used the machine gate and every shard for cross-owner sends. The current implementation rechecks the owner and generation under the destination shard. [Lock map](sharding.md)

The matched single-scheduler comparison of `9622c4d654ed` and `66dcddba8734`
found median paired wall-time changes of −0.93% to +1.69% across seven
workloads (six pairs each). The earlier broad slowdown did not reproduce.
The comparison scripts are in `bench/t02-compare/`.

The guest regression suite now includes these M10 checks:

- A remote wake after idle publication and before semaphore acquisition.
- Group DEL with four schedulers, observed GC offload and no surviving procs.
- Accepted and dropped sends during exit, with fragment accounting through teardown.
- Timer-first and send-first wakeups on two real schedulers under global and
  sharded locking. The fixture checks the FIFO, both timer indices (heap and
  process), enqueue and expiry counts, and matching-message precedence.

- Injected deadline-heap growth failure in `tests/process/ptest`: timed wait,
  exhausted receive scan, and arming a waiting process. Each retries after
  `system_limit` and checks expiry of the retried and original deadlines.

Run `mk tests && rc tests/run.rc` from the project root. See
`tests/multicore/README.md` for individual fixtures.

M10 and R4 are accepted on 9front/arm64. Scheduler and collector children
detach from the machine's note handler before issuing their final credits.
The [R4 record](../milestones/R4-multicore-review.md) covers late DEL,
queue invariants, generation reuse, real steals and the acceptance runs.
Cross-owner send costs are a remaining performance opportunity.

## How to Validate Changes

After any runtime changes, run:
```rc
rc /usr/dave/work/nervous/tests/checkpoint.rc
```

This builds the working tree, runs all regression modes, and saves labeled logs.

## Documentation Structure

See `docs/README.md` for the full documentation index. The key principle:

- **Normative files** (`semantics.md`, `decisions.md`, `bytecode.md`, `format.md`) are the authoritative contract
- **Design rationale files** explain why things are shaped as they are but may use superseded syntax
- **Historical files** (`STATUS-archive.md`, review archives) are for reference only

## Source Code Map

| Area | Key files |
|------|-----------|
| Frontend | `lib/lex.c`, `lib/parse.c`, `lib/ast.c`, `lib/format.c`, `lib/compile.c` |
| Interactive shell | `cmd/nervous/repl.c` |
| Module linking | `cmd/nervous/modules.c` |
| Message I/O and drivers | `lib/sched.c`, `lib/port.c`, `lib/io.nv`, `lib/tcp.nv`, `lib/port.nv`, `lib/port_service.nv` |
| Bytecode | `lib/bytecode.c`, `lib/bcread.c`, `lib/verify.c` |
| Runtime | `lib/value.c`, `lib/process.c`, `lib/pattern.c`, `lib/exec.c` |
| GC | `lib/gc.c`, `lib/alloc.c` |
| Scheduler | `lib/sched.c`, `include/nvsched.h`, `include/nvproc.h` |

See `STATUS.md`'s "Current implementation map" for more detail.
