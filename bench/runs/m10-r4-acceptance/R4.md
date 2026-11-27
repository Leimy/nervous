# Review R4 - Multicore Adversarial Review

## Current review evidence

The suite covers idle publication versus remote wake, group interrupt and
collector shutdown, fragment lifetime during exit traffic, and the two
legal serializations of timer expiry and a remote matching send. The last
fixture runs on two scheduler procs in both lock modes. Its barriers are
outside the runtime locks, and the receiver remains suspended until the
fixture has inspected its queue and the remote send has finished.

## Acceptance on 9front/arm64

R4 is closed for the current single-machine runtime. The accepted lock
layout uses one owner shard for local work and the machine gate plus all
shards for structural operations. The wider T04 mailbox split is deferred.

| Transition reviewed | Protection and evidence |
|---|---|
| Spawn, dispatch, yield | Spawn constructs and publishes the exec under the gate; setup failure reaps the reserved slot before unlock. Dispatch removes one FIFO entry and sets oncpu under the owner shard. An on-CPU wake is deferred until offcpu. The checked scheduler and exitstorm builds walk the affected FIFO on every insertion/removal and validate owner, state, links, length and tail. |
| Steal and migration | Only a runnable slot moves. Under all shards the old FIFO is unlinked, owner changed, then the new FIFO linked. PID generation, exec and mailbox stay with the slot. A fixture transfers one receiver 127 times before consuming its original message. The 200-worker stress case recorded 198 actual steals at N=2 and 199 at N=4. |
| Send, exit and reuse | The gate protects destination lookup, budget check, fragment copy, append and wake. An exited generation cannot receive a later send. Reap removes timer and queue membership, frees the mailbox and exec, and clears deadline state. Slot reuse increments generation; exhausted slots retire. Exitstorm balances accepted/dropped traffic and actual fragment allocations/frees after teardown. |
| GC | The owner marks the heap collecting before releasing its shard. Steal rejects an offloaded or collecting exec. Dispatch folds a completed offload under the heap lock before using the exec. Allocation/fork failures take the error or inline fallback path. Both collector and scheduler children retire their note handler before granting the credit needed by teardown. |
| Lock order and failures | Structural paths acquire the gate then shards in ascending order. Reap releases the local shard before acquiring the gate; the terminal slot remains running during the gap. Interpreter execution, I/O flush, collector execution, fork and blocking semaphore waits run outside runtime locks. Spawn and send still allocate under the gate, a scaling limitation. Deadline growth reserves before changing state; failure/retry exercises all three insertion paths. |

The native checkpoint passed normal, stress-inline and stress-offload suites,
all eight shard smoke cases and the multi benchmark repeats. The extended
evidence runner passed 574 checks with zero failures. Arithmetic, RPC and
all 173 lines of sieve output matched byte-for-byte at N=1, 2 and 4.
Cross-scheduler output from independent writers is compared only where
language ordering is defined. Order, PID and exit-traffic checks run at their original sizes. Their old
2 s and 5 s reply deadlines also measured host speed under forced GC;
all three now await their protocol replies and still check exact results.
Injecting a missing initial sequence number produced a guest deadlock error.

Measured speed remains workload dependent. The small comparison against the
historical T01 baseline flagged timings; it does not isolate a cause. Message
throughput and any further lock split remain performance follow-ups. The
acceptance claim concerns the reviewed protocol and tested interleavings
on this guest, rather than an exhaustive proof of all schedules.

Guest logs: `bench/runs/m10-r4-acceptance/`. Run `mk tests && rc tests/run.rc`
for regressions and `rc tests/checkpoint.rc` for a new measured capture.


## Shutdown review on 9front/arm64

**Stop publication and idle wake fixed.** Before installing a DEL handler,
the CLI and the scale benchmark call `nvmachineprepare` on the quiescent
machine. Run entry preserves that prepared state. A fresh scheduler is
already prepared, and a caller reusing one without a note handler gets an
automatic reset before the next run.

### Stop publication and caller outcome

| Source | Condition and publication | Caller outcome |
|---|---|---|
| Done | `step` sees zero live processes with its local lock held. After releasing it, `schedproc` calls `stopmachine`, which takes the machine gate and all shards in sharded mode. | `NvSchedDone`; the CLI then checks the retained root result, fault, or explicit exit. |
| Idle | Under that same gate, `idle` rechecks dispatch and steal, sets the idle bit, and calls `machineidle`. Every scheduler must be idle, with zero runnable entries, indexed timers and outstanding collections. It commits idle before releasing the gate. | `NvSchedIdle`; the CLI reports deadlock and live-process count. |
| Ordinary error | A step error or failed scheduler fork enters `stopmachine`. Only the scheduler winning the atomic stop transition records its diagnostic under the gate. | `NvSchedError` with that diagnostic. A failed partial startup still joins every scheduler it started. |
| Interrupt | The CLI installs its `atnotify` callback before `nvmachinerun`. An `interrupt` note calls `nvmachineinterrupt`, which attempts the same None-to-reason CAS as the ordinary publishers and releases every idle semaphore without taking locks. | If DEL wins and the drain succeeds, `NvSchedError` with `interrupted`; the CLI prints `scheduler: interrupted`. |
| Drain failure | After leaving its loop, a scheduler whose collector drain fails unconditionally publishes error and its diagnostic under the gate. More than one failed drain may replace the diagnostic. | Intentionally overrides ordinary outcomes so incomplete cleanup is reported. Teardown retries the drain and fails fatally if safety cannot be established. |

The first successful `acasl` from `NvStopNone` publishes the reason.
All concurrent readers use `agetl`. The all-shard gate still makes the
idle snapshot consistent and serializes error text updates. The winning
ordinary error writes its diagnostic before releasing the gate and joining.
A collector-drain error explicitly replaces the stop reason with `aswapl`.

### Wakeup, collector drain, and scheduler join

1. Every ordinary stop publisher and every interrupt handler broadcasts one
   semaphore credit per scheduler, including when another stop reason was
   already set. Sleepers return to `schedproc`, which checks the stop word
   between steps. In-flight quanta and collector work may finish. DEL does
   not forcibly reap the lightweight processes or abort a collection.
2. At idle entry the scheduler checks the stop word and drains stale idle
   credits. It checks the stop word again before publishing its idle bit.
   An earlier DEL makes it return immediately. A later DEL leaves a credit
   for the outstanding or upcoming wait. Ordinary wakeups still use the gate.
3. Each scheduler calls `gcdrain` before advertising completion. First it
   folds each owned exec's completed GC under the owner shard and heap
   lock, waiting as needed for `gcoutstanding == 0`. Separately it requires
   `gccredits == gclaunched`. A child publishes its heap idle before its
   final `semrelease(gcsem, 1)`; either fact alone is insufficient. A
   failed collector fork falls back inline and incurs no child credit.
   Waits are bounded (500 attempts, normally 20 ms each); note-interrupted
   waits can consume attempts.
4. Each nonzero scheduler signals `finished` once after drain, even if it
   recorded a drain error, then calls `_exits`. Scheduler 0 drains itself
   and consumes one credit per successful scheduler fork. A note-interrupted
   join retries; a 60 s timeout is fatal. Only after those credits does the
   caller inspect the final reason and diagnostic. The CLI unregisters the
   handler and clears its machine pointer. `nvschedfree` verifies all drains
   again before releasing runtime, per-scheduler semaphores and the shared
   completion semaphore.

**Late note after a final credit.** Each child calls `notify(retirednote)`
before releasing its completion credit. On 9front this changes only the
calling kernel proc's handler. A DEL in the remaining interval returns via
`noted(NCONT)` without consulting libc's shared handler table or any
machine state. Other notes retain the default action. The parent and live
siblings keep their handlers. A deterministic test holds a scheduler child
after the credit, frees the machine, then sends the child a real note. The
child survives, the shared canary stays untouched, and a separate note to
the parent still invokes it. Removing the handler switch failed the canary
test. GC children use the same credit-and-exit function. The group test
separately exercises live offload during DEL.

### Repeatable two-scheduler regression

From the project root on the guest:

```rc
mk tests/multicore/stoptest && tests/multicore/stoptest
```

The dedicated target compiles `lib/sched.c` with publication and credit-drain
probes. Production builds omit the calls. The probe sends a real kernel
`interrupt` note to the publishing proc; the handler runs
`nvmachineinterrupt`. Targeted delivery fixes the order and avoids a second
group member masking a missing wake. The error input deliberately supplies
a runnable slot without an exec. It exercises the scheduler error path
without faulting a real program.

| Forced ordering | Before repair | After repair |
|---|---|---|
| Handler completes after registration, before run entry | Interrupt became done | Interrupt survives |
| Handler completes immediately before ordinary publication | Interrupt became done / idle / error | Interrupt survives in all three cases |
| Handler runs immediately after ordinary store | First ordinary stop survived | Same outcome and error diagnostic |
| Handler broadcasts before stale-credit removal | Owner reached sleep without a credit | Owner bypasses sleep |

The oracle requires the first published ordinary reason or interrupt to
survive through join, with collector-drain errors allowed to override it.
It also requires that a stopping scheduler bypass sleep or retain a wake
credit. All eight guest cases pass, as do plain machine reuse and DEL
between registration and a second prepared run. `mk tests && rc tests/run.rc`
now builds and runs this fixture and the separate note-group DEL probe.
The late-child case above is part of the same regression executable.

## Purpose

Treat milestone 10 as a semantics-preservation exercise, not merely a parallelism feature. Challenge ownership, wakeup, migration, and shutdown before multicore completion is accepted.

## Adversarial questions

- Can two schedulers ever own, enqueue, execute, mutate, or collect one process simultaneously?
- Can wake-before-sleep, message/timer races, or shutdown lose a runnable process?
- Can migration change PID identity, mailbox order, timer behavior, or process-local heap ownership?
- Can cross-scheduler send observe partially copied messages or exited/reused slots?
- Are locks held across allocation, execution, or blocking operations?
- Does single-scheduler mode produce identical language-visible results?

## Required work

1. State and instrument the ownership transition protocol.
2. Add assertions/counters for duplicate queueing, ownership violations, wakeups, steals, and migrations.
3. Stress adversarial timing with repeated migration, exit, sends, timers, GC, and scheduler sleep/wake.
4. Compare deterministic semantic traces between one and multiple schedulers where ordering permits.
5. Review every lock and semaphore path, including error and shutdown paths.

## Exit criterion

No duplicate ownership, lost wakeup, unsafe migration, cross-heap mutation, or scheduler-dependent semantic result remains; instrumentation supports the claim; and the full aggregate/stress suite passes in one- and multi-scheduler modes.

## Not in scope

Distribution, remote migration, lock-free queues, or scheduler-visible source semantics.
