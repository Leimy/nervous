# Current State

M29 passed the full suite on arm64 and amd64. A Nervous actor dispatches queued jobs through authenticated `rcpu`. The system rebuild runs in a private root on the worker. [Queue and acceptance record](../milestones/29-build-queue.md)

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](../milestones/28-local-supervision.md)

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](../milestones/27-process-monitors.md)

M25 and M26 share one bidirectional connection between a pair of named nodes. A per-host mapper locates the node, and its registry resolves service names to monitored actor proxies. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)

The full guest regression suite passed in normal and inline-GC modes. One offloaded-GC run stopped in the supervised TCP test with a collector still outstanding. The full offload rerun passed. The first run and its server diagnostic are retained. [Verification record](../bench/runs/m25-m26-nodes/results.txt)

M24 adds explicitly connected remote actors. The arm64/amd64 regression distinguishes loss of contact from actor exit and rejects an old identity after a same-address restart. [M24](../milestones/24-distributed-messaging.md)

M23 is installed and its focused regressions passed in all three GC modes. On the LAN, two arm64 workers and one amd64 worker returned 168 primes through 1,000 both before and after an injected worker loss in separate runs. The remaining checkpoint failure concerns M20 frame expiry. [M23 verification](../milestones/23-configurable-pool.md#verification)

## Accepted through M22

M11–M14 established fault reasons, one-shot local monitors, atomic monitored spawn and cancellation. M15 added message-based I/O for inherited streams, files and TCP. M16 added static source imports and external drivers. M17 added supervised services and events. M18 introduced multi-client TCP handlers, M19 bounds dispatched driver calls on request, and M20 bounds TCP frame assembly independently. The M23 full checkpoint stopped in the M20 supervised TCP whole-frame expiry test. The TCP regression exercised uninterrupted client connections after a driver crash or timeout, listener reuse and DEL with an outstanding request at one, two and four schedulers. [Checkpoint summary](../bench/runs/m23-configurable-pool/summary.txt)

## M10 and the R4 review

Milestones 00–09 and R1–R3 are complete. M10 has segmented process storage,
per-scheduler queues, shared-memory scheduler procs, per-owner deadline
heaps and the first lock split. Local dispatch, receive and GC use the
owner shard. Cross-owner sends still take the machine gate and every shard.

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
| Module linking | `cmd/nervous/modules.c` |
| Message I/O and drivers | `lib/sched.c`, `lib/port.c`, `lib/io.nv`, `lib/tcp.nv`, `lib/port.nv`, `lib/port_service.nv` |
| Bytecode | `lib/bytecode.c`, `lib/bcread.c`, `lib/verify.c` |
| Runtime | `lib/value.c`, `lib/process.c`, `lib/pattern.c`, `lib/exec.c` |
| GC | `lib/gc.c`, `lib/alloc.c` |
| Scheduler | `lib/sched.c`, `include/nvsched.h`, `include/nvproc.h` |

See `STATUS.md`'s "Current implementation map" for more detail.
