# Tests

[M47](../milestones/47-multicore-jit.md) runs under `mk jit-check` on 9front ARM64 and AMD64. [Arena tests](jit/arena.c) check two independent pins across first-flush failure and release. The [multicore driver](jit/multicore.rc) checks shared loops, allocating callbacks, AVL, peer progress, offloaded collection and fallback. A separate grant oracle moves paused actors across two scheduler contexts and compares each live frame with the interpreter. Read the [kernel prerequisite](../tools/jit/README.md) first.

[M47 progress watchdog](../bench/runs/m47-qlock/README.md#optional-progress-watchdog) checks for a stalled four-scheduler run on ARM64 9front. Run `rc bench/runs/m47-qlock/capture.rc check` to verify lock ownership and stack capture against a forced stall and a slow, progressing workload.

The [M46 test](io/resident-jobs.rc) runs one writer through two connections from source and saved bytecode. The [LAN version](io/hybrid-peer/resident.rc) cuts the real TCP connection with one active callback and three waiting jobs. It checks the offline journal on zombie before a second client can connect. [Run with `-resident`](../milestones/46-resident-jobs.md#reproduce) for just this trial. The default run and `-jobs` include it.

The [paired build check](../bench/runs/m46-jobs/paired.md) runs manually outside this suite. It builds the suite itself on two independent workers.

The [M45 job driver](io/jobs.rc) checks durable admission and restart recovery from source and saved bytecode. The [LAN regression](../milestones/45-durable-jobs.md) drops the real TCP connection after acceptance, then separately crashes two workers on zombie after durable starts. Fresh VMs verify one safe retry and one uncertain outcome. A second TCP cut drops the reconciliation reply. After restart the test checks the saved decision and the single external receipt. The queue trial fills 33 slots, checks overload and compacts with live work. Both VMs restart before retrying the retired IDs. The [deadline trial](../milestones/45-durable-jobs.md#worker-deadlines) monitors blocked and spinning callbacks, checks that a queued job finishes and compares the journal after restart. Run the job cases alone with the `-jobs` option.

The [M44 pool driver](service/pool.rc) runs a four-worker example and checks saturation, FIFO order, timeouts before and after handoff, worker replacement, restart credit renewal, zero budget, owner exit and shutdown. [Run the focused checks](../milestones/44-bounded-services.md#validation)

The [stream fixture](io/pool-stream.nv) tests expiry, disconnect and protection of running and queued jobs through a pipe. The [LAN regression](../milestones/44-bounded-services.md#distributed-admission) also hangs up SSH with 36 live reservations and runs two zombie peers against one limb pool. The first fills it, the second gets half and completes work, and the first refills it. The [submitted-work test](../milestones/44-bounded-services.md#submitted-work) fills all four workers and 32 waiting places with A jobs, checks that B gets the next turn after submitting, and verifies all 36 A replies. The [stuck-worker check](../milestones/44-bounded-services.md#stuck-workers) then blocks four workers, verifies B can finish and rules out replay of A’s jobs. The [restart check](../milestones/44-bounded-services.md#restart-budgets) makes A crash three workers. B gets two explicit queue rejections and three successful results from running jobs.

The [isolation check](../milestones/44-bounded-services.md#per-client-failure-isolation) repeats the faults with a per-client threshold. A loses its queued job and both of its gateways refuse new reservations. B finishes both queued jobs and a new request on the replacement while its original three workers stay busy. Local checks cover waiting grants, automatic readmission and the shared restart limit.

The [hashmap driver](process/hashmap.rc) exercises [the same program](process/hashmap.nv)
from source and verified saved code. It checks old snapshots against
`maps`, long shared prefixes, full-hash collision trees, actor copies,
inline and offloaded collection, heap and traversal limits, peer progress
and invalid bytecode. `mk jit-check` also compares interpreter and JIT
results, reductions, sends and collection counts. For a focused run
after `mk jit` on 9front use

```rc
rc tests/process/hashmap.rc `{pwd} /tmp/nervous-hashmap-$pid jit
```

The [M43 collections driver](process/collections.rc) runs from `tests/run.rc`.
It checks ordered map updates and deletion, sets, sorting, exact mixed keys,
actor copies and traversal limits from [the same fixture](process/collections.nv).
The [function driver](process/functions.rc) checks captured environments,
indirect calls, tail recursion, callback order and faults, reduction counts,
heap growth and limits, scheduler progress, local delivery, guard rejection,
REPL reloads, formatting and saved bytecode. [Focused commands](../milestones/43-collections.md#validation)

The [wide multiply cases](process/exectest.c) jump back to a multiply
that overwrites its left input. They check tagged and boxed products,
signed overflow, forced collection and exact charges with quanta of
one to six reductions. Run them with `mk exectest` and
`tests/process/exectest`.

The [executor oracle](process/exectest.c) compares indirect register
calls with traced tuple dispatch at quanta 1 through 16. It forces stack
growth, retries after collection with one reduction left, moves boxed
captures between slices, checks overlap on a tail call and tests a valid
function that needs X0. `mk jit-check` exercises
[direct and guarded leaves](jit/callbacks.rc) through changing code, new
captures, arithmetic fallback, forced collection, heap limits and a
competing actor. The controls compare answers and reductions. On
ARM64 and AMD64 the `wide` fixture also requires native activity with
two changing captures and a 64-bit literal. It repeats with off-process
GC and checks fallback for a multiplier outside the signed 32-bit range.
On AMD64 the driver also checks that linked calls remain inactive.

[Allocating update loops](jit/updates.rc) compare direct `hashmap.put` and
callbacks ending in `put` or `remove` against the interpreter. The
[grant sweep](jit/grants.c) checks live frames, heap cursors and fractional
work after each grant, including collections between slices. The actor
cases check a runnable peer, all 4,096 values, captured terms, old map
versions, collision buckets, wide arithmetic, overflow and fallback with
explicit limits or multiple schedulers. Run `mk jit-check` from the root.

The [iteration driver](process/iteration.rc) checks short-circuiting,
callback order and failures, exact keys, map updates, stable priorities
and alternating queue operations. It verifies pause and resume on both
cursor kinds and a reader actor with a CRLF split across reads. The
[fixture](process/iteration.nv) runs from source and saved bytecode
with additional forced collection and off-process GC checks.

[Actor service checks](../milestones/41-actor-services.md#acceptance-on-limb)
run under `tests/run.rc`. The focused driver covers both source and saved
bytecode at one, two and four schedulers, including late replies after
timeout and monitored failure during initialization.
The [supervisor checks](service/supervisor.rc) also cover startup
timeouts, budget exhaustion and renewal, sibling isolation, owner loss
and shutdown during initialization.

The [stream fixture](io/node-stream.rc) tests named RPC from source
and saved bytecode, including stalled lookup, full sessions, delayed
and overlapping replies, actor exit and disconnection. The TCP pair
fixture checks refusal on a plain session. The separate [LAN run](../milestones/41-actor-services.md#authenticated-named-node-rpc)
cuts a real SSH connection while a call is pending and reconnects
from the same VM. The [durable counter check](../milestones/41-actor-services.md#durable-counter-recovery)
holds a committed reply, replaces the writer, restarts the backend
and compares the journal after retry. The local stream fixture also
runs both launchers and checks torn intents, torn acknowledgments and
corruption. A [second LAN trial](../milestones/41-actor-services.md#restarting-both-vms)
waits for both VMs to exit before a fresh client retries from disk.
It then [compacts both logs](../milestones/41-actor-services.md#receipt-retirement),
restarts both VMs again and verifies rejection of the original request.
The pipe test also checks bounded sizes over 34 adds, interrupted
installation, a repeated retirement, overflow and another client's receipt.
Both fixtures drop a reply in the middle of an eight-operation window,
restart both VMs and check retired, live and conflicting retries.
The client actor tests race two callers across compaction, check
startup rejection of corruption, verify shutdown on owner loss and compare
in-memory state with replay after a lost reply. The paired [outbox benchmark](../bench/runs/m41-outbox/README.md)
uses `-actor` on the LAN driver.
The [grouped retirement test](../milestones/41-actor-services.md#grouped-retirement)
drops the acknowledgment after one checkpoint, restarts both VMs and
checks all eight retired IDs. The local run also resumes partially
installed outboxes. Use `-groups` for the separate paired benchmark.
The [persistent RPC checks](../milestones/41-actor-services.md#persistent-rpc-channels)
exercise crossed replies, timeouts, overlap, owner loss, service exit
and connection loss. The `-channels` LAN run times both channel modes.
The [pipeline check](../milestones/41-actor-services.md#independent-writes)
drops a connection with four pending intents, restarts both VMs and
retries a mixture of committed and uncommitted writes. Pass `-pipeline`
to the LAN driver for the separate throughput comparison.
The [retirement benchmark](../bench/runs/m41-retirement/README.md)
runs separately with the LAN driver's optional `-batch` argument.

Run `mk jit-check` separately on AMD64 or on ARM64 with the
[required kernel fix](../tools/jit/README.md). Both backends
exercise the [shared code arena](../tools/jit/README.md#shared-code-arena)
through allocation failures, partial release and repeated teardown.
The AMD64 check also requires a leading page and page-aligned
flushes. Both backends run loop-heavy and AVL-heavy code in both
orders within a process. Each order must publish more than five
loop sites, record native AVL descents and match the interpreter's
answer and reduction total.

The [selector oracle](jit/selector.c) checks actor isolation, five-slot
eviction, the 249/250-reduction boundary, immediate fallback and retry
after allocation failure. It runs the [same function](jit/selector.nv)
on short and long inputs in two interleaved actors. Each yield is
checked against the interpreter before and after a moving collection.
Expect nonzero actor histories on ARM64 with child saving disabled,
and zero on AMD64. Both child settings run in `mk jit-check`.
[Adaptive path selection](../tools/jit/README.md#adaptive-path-selection)

For [direct leaf calls](../tools/jit/README.md#native-continuation)
the ARM64 driver compares the committed VM state and heap with the
interpreter at 78 remaining grants for each of eight work remainders.
It collects before resumption and interleaves two actors with tiny
retries. Expect 624 scheduled leaf pauses. The `through_fair` fixture
also runs with direct calls disabled to check ordinary frame progress.
AMD64 exercises the frame path with direct calls requested.

[Resumable children](../tools/jit/README.md#resumable-child-calls) add
616 first-iteration grants on ARM64. Compare every register and frame,
fractional work and heap usage, collect, then resume natively or under
tracing. The [long child](jit/child.nv) must give a peer time to reply.
The driver checks the answer and reductions against the interpreter,
the default and disabled settings, ARM64 opt-in, limits and the AMD64
fallback.

The focused list driver takes the absolute project path and a fresh results directory. The aggregate includes this fixture, malformed list bytecode, REPL bindings, and the list-based Day 4 solver. [M32 commands and host coverage](../milestones/32-lists.md)

The puzzle suite runs both published Perilous Pier samples from source and saved bytecode. Both answers are 16. A second fixture returns 4 for independent lines and 2 for the joined barcode, so swapping the entry points fails the regression. [Day 4 example](../examples/README.md#2026-day-4--perilous-pier)

The aggregate puzzle suite runs all published Foggy Forest samples for both parts from source and saved bytecode. Grid fixtures cover loaded and incremental grids, persistent updates, bounds and reader closure. [Puzzle runner](puzzles/run.rc) · [M31](../milestones/31-grid-collections.md)

`mk tests` builds `tests/process/timercheck`. The aggregate runs it to exercise earlier rearming, cancellation, expiry before park, and joining a sleeping helper. `tests/process/schedtest` also interrupts a running machine with an armed deadline and checks that its timer PID disappears.

`tests/repl/run.rc` checks worker state across prompts and mailbox order after a receive body faults. [M30 transcript and semantics](../milestones/30-repl.md)

`tests/run.rc` includes the M29 queue regression. It checks concurrent submission, exclusive dispatch and restart after an unconfirmed worker outcome. [Focused test and two-host results](../milestones/29-build-queue.md#regression)

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](../milestones/28-local-supervision.md)

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](../milestones/27-process-monitors.md)

Tests are organized by the milestone and semantic contract they exercise.

## Authenticated node streams

`mk tests && rc tests/run.rc` exercises two services on an inherited stream, monitor delivery on disconnect, and rejection of the wrong peer name. It runs the stream fixture from source and saved bytecode.

For the two-host SSH regression, build the amd64 receiver with the pinned Go version, copy it to limb, and run the following from the project root on limb. Supply zombie's numeric address and the absolute receiver path. This separately exercises key rollover, a forced TCP drop, and reconnect to one persistent listener. [Build and setup](../milestones/33-authenticated-streams.md#reproduce)

```rc
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept
```

## Frame re-entry

From the project root run `mk tests` and `rc tests/run.rc`. The process executor test compares fast and traced execution at yields and GC requests for quanta 1 through 32. It checks frames, registers, reductions, result and fault across stack growth, boxed arithmetic and moving GC. The frontend fixture runs from source and saved bytecode. One actor signals a peer during a register-call loop and requires its reply with a zero-timeout receive on one scheduler. The peer must have received CPU time before the loop finishes. [Fixture](frontend/register-calls.nv) · [Two-host acceptance](../bench/runs/register-calls/reentry/default-validation.txt)

## Floating point

From the project root, run `mk nervous && rc tests/process/float.rc`. The aggregate also runs this fixture. It checks finite literals, mixed arithmetic, exact mixed ordering, patterns, messages and wire encoding from source and saved bytecode at one and four schedulers under GC stress. Separate cases check arithmetic faults, malformed wire input and rejection of a nonfinite bytecode constant. [Numeric contract](../docs/semantics.md#floating-point)

## Local monitor regressions

Run `mk tests && rc tests/run.rc` from the project root. The aggregate covers the monitor bytecode verifier, hostless execution, registration rollback, reserved mailbox capacity, cross-owner wakeup, stale PIDs, fragment lifetime and the source-level notification protocol at one, two and four schedulers. See [M12](../milestones/12-local-monitors.md) for the acceptance checkpoint.

## Full guest checkpoint

From any directory:

```rc
rc /usr/dave/work/nervous/tests/checkpoint.rc
```

The runner builds the **working-tree** CLI, tests and benchmarks (no install),
then runs, sequentially:

1. The full regression suite in normal, GC-stress inline, and GC-stress
   off-process modes. Each suite already includes the multicore fixtures at
   `-p 1/2/4`; C fixtures keep their own explicit GC settings.
2. `bench/shards.rc smoke`, checking the same-build global/sharded controls.
3. The small benchmarks and an exact-count comparison with
   `bench/runs/T01-small.txt`, if present. Cost flags need human review;
   they do not fail the run.
4. Three captures of `bench/run.rc multi` (ring, sieve and CPU/GC shape at
   `-p 1/2/4`), each with a `benchcmp` table. These are measurements, not
   additional golden-output tests. Review against the immediate previous
   checkpoint and retain historical T01 as a separate comparison;
   scheduling-dependent count differences are not automatic failures.

It prints progress and creates `bench/runs/checkpoint-<pid>/`, containing
`summary.txt`, a start timestamp, and a separate combined stdout/stderr log
for every step. The first failed command stops the runner with a nonempty
exit status, prints its log, and preserves all evidence. No `tee` pipeline
can hide a failed command. An optional single argument chooses a **new**
results directory (relative to the invoking directory); its parent must
exist. Existing directories are refused, never overwritten. Inherited
`nervous_gcstress` and `nervous_gcoffload` do not select the test modes.

The [latest full checkpoint](../bench/runs/m23-configurable-pool/summary.txt) stopped in the supervised TCP frame test. The worker-pool suite can also run independently. The [M10/R4 checkpoint](../bench/runs/m10-r4-acceptance/R4.md) records multicore acceptance. The aggregate includes deterministic idle/wake and group DEL/no-orphans regressions. Timing flags require separate review. The runner has no external watchdog.

The subsequent M11 compatibility baseline checks faults, explicit exits and child isolation at N=1/2/4. Run it separately from the root with `mk nervous && rc tests/process/fault-baseline.rc`.

The first complete user run, `bench/runs/checkpoint-20674/`, passed all
regression modes and shard smoke checks; the coordinator inspected the logs.
The small comparison had no count changes but four cost flags, retained for
review rather than called a performance pass. See
`bench/checkpoint-results.md` for measurements and remaining scope. The
runner's failure paths have not been deliberately fault-injected.

## T02 additions (passed checkpoint-779643)

The same checkpoint command now includes these tests through the existing
process and memory suite executables; no new manual invocation is needed:

- `ptest`: indexed timer growth past eight, ordered firing, reverse-index
  invariants, re-arm without stale accumulation, cancellation/exit/reuse,
  wake/steal/reblock, both timer/send orders in the deferred-wake window,
  and configured maxduration boundaries.
- `schedtest`: timeout eligibility with a permanently runnable peer at
  quanta 1 and 10, both lock domains; tie order and timer storage accounting;
  real scheduler procs with a shared logical clock at N=1/2/4.
- `offloadtest`: expiry for the collecting process itself, no premature
  dispatch, no duplicate enqueue, and message-first rescan after GC.

Checkpoint-779643 passes these additions and the full suite in all three
invocations; the raw logs were inspected. See `bench/T02-results.md`.
Checkpoint-20674 predates these changes and is the pre-T02 comparator.
At checkpoint-779643: the small suite has 12 timing flags
against T01, and is 6.3..9.5% slower than checkpoint-20674. The heap's new
per-slot index and retained array capacity also change footprint figures.
The no-deadline fast path avoids clock reads; no new heap-sizing policy was
introduced. The subsequent matched A/B and R4 results are in `docs/CURRENT-STATE.md`.

## Individual suites

- `frontend/`: Nervous source paired with expected AST or diagnostics.
- `bytecode/`: symbolic bytecode paired with expected verification, disassembly, trace, value, or fault.
- `vm/`: single-process VM values, faults, arithmetic, calls, and traces.
- `pattern/`: transactional matcher and clause-selection behavior.
- `process/`: PID/Ref identity, copied FIFO mailboxes, and selective receive.
- `cli/` and `process/cli/`: command behavior, source results and diagnostics.
- `memory/` and `multicore/`: GC, ownership, shutdown and concurrency checks.

Prefer small textual golden cases. Each failure should name the source fixture and show the smallest useful difference.

Build every accepted test executable, then run the aggregate regression suite:

```text
mk tests
rc tests/run.rc
```

`mk tests` only compiles artifacts. `tests/run.rc` executes frontend golden tests, symbolic bytecode, the one-process VM, transactional patterns/compiler lowering, and process/mailbox/resumable-execution suites in that order. Individual suite runners remain available for focused diagnosis.

Tests should not rely on scheduler timing unless the test specifically exercises timing. Concurrency tests should communicate completion through Nervous messages rather than sleeping for guessed intervals.

## M13 immediate child exit

`tests/multicore/spawn-monitor.nv` checks monitored spawn at one, two and four schedulers. The scheduler fixture also forces the child to exit between consecutive parent instructions and checks rollback when the parent cannot reserve a notification. Both run through `rc tests/run.rc`.

## M15 helper-backed read experiment

From the project root, run `mk tests`, then `./nervous -c tests/io/read.nv >/tmp/nervous-read-$pid.nvb` and `tests/io/readtest /tmp/nervous-read-$pid.nvb` in the same rc shell. Remove that bytecode after the run. The aggregate suite runs all three pipe cases automatically. The same binary also forces native reply reservation to fail and verifies that the original byte is still in the pipe.

The CLI regression keeps the pipe writer open until an unrelated actor prints its readiness marker. It checks short binary reads and EOF under both source and saved bytecode, then exercises explicit close and DEL with a blocked read at N=1/2/4. The probe waits for output EOF and checks the exit status with the writer still open in both shutdown cases. To run it alone after `mk tests`:

```rc
./nervous -c tests/io/stdin.nv >/tmp/nervous-stdin-$pid.nvb
tests/io/inputprobe ./nervous tests/io/stdin.nv /tmp/nervous-stdin-$pid.nvb
rm /tmp/nervous-stdin-$pid.nvb
```

## M15 native output

After `mk tests`, run the probe from the project root:

```rc
./nervous -c tests/io/stdout.nv >/tmp/nervous-stdout-$pid.nvb
tests/io/outputprobe ./nervous tests/io/stdout.nv /tmp/nervous-stdout-$pid.nvb
rm /tmp/nervous-stdout-$pid.nvb
```

The private 9P sink holds the stdout write until a peer reads stdin and emits its progress marker. The probe checks the three payload bytes, releases the write and verifies the reported count. Close and DEL must flush a pending write. A real closed pipe exercises the error path at N=1/2/4, and a short 9P reply checks that the VM reports two bytes without retrying.

## M15 files, TCP and device lifetimes

The aggregate suite includes file ownership, capacity and reuse, numeric TCP connections in the guest namespace, and DEL during accept. The TCP fixture needs one configured local IPv4 address in `/net/ipselftab`. It binds that address on an ephemeral port and connects from the same guest.

For a focused run, build with `mk tests` and run these commands from the guest project root:

```rc
root=`{pwd}
work=/tmp/nervous-files-$pid
mkdir $work && rc tests/io/files.rc $root $work && rm -r $work
```

The stdin probe above also checks contention, timeout followed by late delivery, and requester exit with the pipe still blocked.

## Modules and external drivers

The aggregate suite builds the external C driver, checks module diagnostics and drives the pipe protocol. To run the focused cases on 9front:

```rc
mk tests
root=`{pwd}
work=/tmp/nervous-modules-$pid
mkdir $work && rc tests/modules/run.rc $root $work && rm -r $work
```

The TCP echo fixture in `tests/io/files.rc` also exercises module imports. Its saved-bytecode cases remove all imported sources during execution.

## Actor-opened C drivers

The aggregate suite builds a native driver and runs `tests/port/open.rc`. To repeat just this regression from the guest project root:

```rc
mk all tests || exit build
root=`{pwd}
work=/tmp/nervous-open-port-$pid
mkdir $work && rc tests/port/open.rc $root $work && rm -r $work
```

On failure, inspect the fixture in `$work/open-port`. The DEL case records the native PID in `driver.pid` and the VM diagnostic in `interrupted`.

## Driver services and strings

The aggregate suite runs the C journal, event-channel and string regressions. To run just these cases on the guest:

```rc
mk tests || exit build
root=`{pwd}
work=/tmp/nervous-services-$pid
mkdir $work && rc tests/port/services.rc $root $work && rm -r $work
```

On failure inspect `$work/services`. The fixture saves the journal, formatted source, compiled bytecode and diagnostics. [Guest results](../bench/runs/m17-driver-services/summary.txt)

## Supervised TCP service

From the guest project root, run:

```rc
mk tests || exit build
root=`{pwd}
work=/tmp/nervous-supervised-tcp-$pid
mkdir $work && rc tests/io/supervised-tcp.rc $root $work && rm -r $work
```

The test uses a configured local IPv4 address and a kernel-selected port. A failure leaves the address, request journal, driver PID and server diagnostic in `$work/supervised-tcp`. [Acceptance cases](../milestones/18-supervised-tcp.md)

## Supervised driver deadlines

The [driver service fixture](#driver-services-and-strings) checks the exact timeout result, replacement budget and native driver cleanup. The [TCP fixture](#supervised-tcp-service) also runs the timed server from source and saved bytecode at N=1/2/4. Its journal must contain exactly one `b` for the request that stalled. [Guest checkpoint](../bench/runs/m19-driver-deadlines/summary.txt)

## TCP frame deadlines

The supervised TCP fixture also runs the finite frame deadline from source and saved bytecode at one, two and four schedulers. From a built project root, run the following with a fresh work directory.

```rc
work=/tmp/nervous-frame-check-$pid
mk tests && mkdir $work && rc tests/io/supervised-tcp.rc `{pwd} $work && rm -r $work
```

The probe fills four handler slots, trickles bytes across header and payload boundaries, checks native worker PIDs and reads the driver journal. [M20 acceptance](../milestones/20-frame-deadlines.md)

## TCP worker pool

From the project root on 9front, run the following with a configured local IPv4 address. The fixture launches two worker VMs and a coordinator, then checks normal distribution, an interrupted worker, an expired job and loss of both endpoints. Failures retain the case directory with both worker logs and the coordinator result.

```rc
work=/tmp/nervous-prime-check-$pid
mk nervous && mkdir $work && rc tests/io/worker-pool.rc `{pwd} $work && rm -r $work
```

The coordinator keeps one session per active worker, with one job outstanding on each. The fixture interrupts a worker on its second job and checks every completed range and accepted connection. [M22](../milestones/22-persistent-connections.md)

M23 accepts up to eight worker addresses. The aggregate checks multiple losses with a busy survivor. The optional LAN fixture starts three workers across two hosts and interrupts the remote VM after acceptance. [API and rerun instructions](../milestones/23-configurable-pool.md)

## Distributed messaging

The aggregate includes the two-VM counter test. From the project root, `rc tests/io/distributed.rc /tmp/nervous-dist-$pid 192.168.1.6` repeats it across the arm64 and amd64 hosts. [Disconnect and restart assertions](../milestones/24-distributed-messaging.md#regression)

The aggregate also runs `node-pair.rc`, `node-race.rc` and `node-map.rc`. The pair and mapper runners accept a second-host argument. The race fixture gates both outbound dials before admitting handshakes. [Node sessions](../milestones/25-node-sessions.md) · [Starting and using the mapper](../milestones/26-node-mapper.md)
