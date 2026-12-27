# M44 bounded services

Acceptance checks passed. Local and remote clients share a bounded worker pool. A service can
decline work explicitly and recover its worker count after a callback
fault. [API](../docs/pool.md) · [Example](../examples/pool.nv) ·
[Four-scheduler measurements](../bench/runs/m44-pool/README.md)

## Acceptance

The [regression](../tests/service/pool.nv) uses messages as barriers.

1. Hold four workers inside callbacks. Confirm a waiting ticket expires
   and disappears without delivering a marked job.
2. Admit 32 tickets in a known order. Reject the next request with
   `'busy` and verify the peak. Fail just one of the four workers.
   Its caller gets the exit detail. With three siblings still held, a
   replacement has to complete all 32 requests in FIFO order.
3. Trigger a divide-by-zero fault. Verify the failure count and make a
   successful follow-up call. Neither failure causes automatic replay.
4. With no waiting room, time out an already running callback. The next
   call must still get `'busy`. Release the callback, reuse its slot and
   verify no late answer reached the caller.
5. Shut down with one active and one queued job. Reject the waiting job,
   let the callback receive its own release, join the workers and check
   for stray messages. Separately verify shutdown on owner exit.

## Validation

Before remote admission, the normal suite passed 563 checks on limb (ARM64) and zombie (AMD64).
The focused tests also passed with collection stress on both machines.
The driver checks the example and regression from source and saved
bytecode at one and four schedulers. Use a scratch checkout.

```rc
rfork e
nervous_gcstress=0
mk tests && rc tests/run.rc
work=/tmp/nervous/m44-check-$pid
mkdir -p /tmp/nervous
nervous_gcstress=1 alarm 60 rc tests/service/pool.rc `{pwd} $work
```

The focused driver creates the final directory. Remove just that directory
after success. The full suite handles its own temporary files.

## Distributed admission

[Pool API](../docs/pool.md#distributed-admission) · [Fixture](../tests/io/pool-stream.nv) · [LAN driver](../tests/io/hybrid-peer/lan.rc)

Run from limb with an existing [test receiver](33-authenticated-streams.md).
Use the actual path to the cross-built Plan 9 AMD64 receiver. The default
LAN regression includes this check. The optional flag isolates it.

```rc
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -admission
```

Limb dials the pinned SSH receiver on zombie. Both ends can initiate work
over the authenticated stream. The limb VM, pool and gateway stay alive
across the two connections.

1. Zombie obtains 36 tickets without sending a job. Both a 37th remote
   reservation and an ordinary local call get `'busy`. A second route
   cannot cancel a ticket held by the first. Limb checks 36 charged places
   and no callbacks before it signals the external driver.
2. With zombie still waiting for a barrier reply, the driver verifies
   live endpoints and hangs up that trial's TCP connection. Limb observes
   `'noconnection`, checks for zero active and zero pending tickets and
   verifies no callback ran. The entire limb trial is limited to 60
   seconds, shorter than the 120-second lease.
3. A fresh zombie backend fills all 36 positions again. The old ID fails.
   Submitting 41 on a fresh ticket returns 42. Reusing that ticket or
   a canceled ticket fails. Closing the link frees the remainder while
   the session is still live. Only one callback ran.
4. The LAN audits found zero remaining receiver and backend workers and
   zero Broken processes for both sessions. The [local stream suite](../tests/io/node-stream.rc)
   also checks lease expiry on a healthy connection, source execution
   and saved bytecode at four schedulers.

The private pipe test also passed under collection stress at one and
four schedulers.
[Focused LAN log](../bench/runs/m44-pool/admission.txt)

## Per-peer fairness

Both the default LAN regression and `-admission` run two zombie VMs
concurrently against one four-scheduler limb VM. Each SSH stream has
a distinct pinned server key. Limb assigns [peer labels](../docs/pool.md#sharing-reservations-between-peers)
in its export configuration.

1. A fills all 36 places. Limb sees zero assigned, zero queued and 36 held.
   Opening a second gateway for A under the same label earns no extra share.
2. B reserves 18 and gets a busy reply on the next attempt. A cannot
   take one back through either gateway. A's newest ticket returns
   `'stale` and the marked job never runs.
3. With A still holding 18 tickets, B submits 41 and receives 42. B closes
   its route. A refills all 36 places and uses its oldest ticket to
   submit 7 and receive 8. [Reservation results](../bench/runs/m44-pool/fairness.txt)

The local pipe check uses one worker and three waiting places. A submits
two jobs ahead of two older unused tickets. With one callback blocked
and the other queued, B can displace only the two holds. Both submitted
jobs complete in order. The check runs from source and saved bytecode.
It also passed with GC stress at one and four schedulers on limb.

## Submitted work

The same two SSH sessions then exercise [fair dispatch](../docs/pool.md#scheduling-submitted-jobs)
on the same pool. The flood generator sends the existing gateway messages
directly on one proxy. It uses distinct job numbers to check all replies.
The normal client API still serializes commands on a link.

1. A submits 36 jobs. Hold four callbacks at message barriers and verify
   32 queued jobs, zero unused tickets and no room for an immediate grant.
2. B uses `reserve_wait`. Confirm one waiting peer. A second B route gets
   `'busy`. Release one callback. The same worker starts another A job
   while B holds its grant. Limb sees four active, 31 queued and one held.
3. Once B has submitted, release that worker again. B must run next and
   return 43. Before releasing the other three workers, verify that the
   fourth has already returned to A. A still has 30 jobs queued.
4. Drain A, check 36 distinct answers and verify the pool has zero active,
   queued, held or waiting requests. Both SSH sessions exited with no
   receiver or backend workers and zero Broken processes.
   [LAN results](../bench/runs/m44-pool/submitted.txt)

The private pipe repeats the flood from source and saved bytecode. It also
limits the standby line to one, checks client timeout and lease expiry,
and disconnects with a waiting request. The local pool checks three-way
rotation, FIFO order and removal without losing a turn. The flood also
passed under GC stress with one and four schedulers on limb.

## Stuck workers

Both LAN modes reuse the two authenticated zombie connections with a
second four-worker pool on limb. Each [callback has a 1.5-second limit](../docs/pool.md#worker-deadlines).
The clients wait up to five seconds per submission.

1. A submits four distinct jobs on four routes. Each records its ID and
   worker PID, then waits indefinitely. Verify all four are running before
   letting B submit 43. Observe B queued behind four occupied workers.
2. Monitor each original worker. All four fault with `deadline_exceeded`.
   B gets 44 from a new PID. A gets four deadline errors and reusing any
   original ticket returns `'stale`.
3. Hold four follow-up callbacks concurrently. Check four distinct fresh
   worker PIDs, then release them and drain. The failure count stays at
   four. Check for duplicate entries after joining all workers. Both SSH
   trials leave zero receiver and backend workers and zero Broken processes.

[LAN results](../bench/runs/m44-pool/deadlines.txt) · [Run with -admission](#distributed-admission)

The local pipe runs this case with a 500 ms callback limit. The service
tests also cover a CPU loop, overlapping receive timeouts, token identity,
nested arming and shutdown. A fake scheduler clock checks exact expiry,
timer replacement and slot reuse. The worker and pipe checks passed under
GC stress at one and four schedulers. All 569 ordinary checks on limb, the ARM64 JIT checks and the full
limb-to-zombie regression passed.

## Restart budgets

[Pool API](../docs/pool.md#restart-budgets) · [LAN results](../bench/runs/m44-pool/restart-budget.txt) · [Run with -admission](#distributed-admission)

The two zombie clients share a fresh pool on limb. Four workers have
32 pending places, a 15-second callback limit and two replacement starts
per rolling minute. The test uses barriers and worker monitors.

1. B holds three callbacks open. A crashes the fourth worker and its
   replacement with division by zero. At each entry check the worker PID,
   failure count and remaining credits (2, 1, 0).
2. Hold A's third callback until B submits two more jobs. Verify four
   assigned jobs, two queued and no unused reservations before triggering
   the third fault. A gets three worker errors. Both queued B jobs get
   `'restart_limit` before the three running jobs are released.
3. Verify that admission fails during drain. Release B's active jobs,
   check replies 12, 13 and 14 and observe three normal worker exits.
   The pool exits with `'restart_limit`. A new reservation still fails.
   Check for duplicate callbacks and any execution of the rejected jobs,
   then retire both gateways. Both SSH audits report zero workers and
   zero Broken processes.

The ordinary stream regression runs the same case over a pipe from source
and saved bytecode. Local tests cover invalid limits, zero replacements,
worker deadline faults, renewal, normal shutdown and owner exit.
The focused pool and pipe tests passed with GC stress on limb. All 570
ordinary checks on limb and the full limb-to-zombie LAN regression passed.

## Per-client failure isolation

[Pool API](../docs/pool.md#per-client-failure-isolation) · [LAN results](../bench/runs/m44-pool/isolation.txt) · [Run with -admission](#distributed-admission)

Repeat the two-peer test with five shared replacement credits per minute
and a quarantine threshold of three. Both of A's gateways on limb use
the same authenticated peer label. B has its own label.

1. B holds three of four workers. A crashes the fourth twice, alternating
   gateways. Hold A's third callback until the pool has three submitted
   jobs queued (one A, two B) and one unused A ticket.
2. Trigger A's third fault. Verify three worker errors, rejection of A's
   queued job, revocation of its unused ticket, and `'quarantined` on both
   gateways and a fresh route. Verify the failed jobs ran once and the rejected job never ran.
3. Keep B's three original callbacks blocked. Confirm one replacement
   executes both queued jobs and a new B request, returning 22, 23 and 24.
   Check three failures, two remaining shared credits and no queued or
   held slots. Release the three callbacks, check their replies, then
   verify an empty pool and normal shutdown.

The local test also checks automatic readmission after renewal, removal
of a waiting reservation, immediate grants for two unaffected waiters,
and terminal shutdown when two peers together exceed the shared limit.
The [stream fixture](../tests/io/pool-stream.nv) runs over a private pipe
from source and saved bytecode as well as over SSH.

The focused pool and pipe checks passed under GC stress on limb.
All 571 ordinary checks and the full limb-to-zombie regression passed.
Both SSH audits returned zero receivers, backends and Broken processes.

## Remaining scope

[M45](45-durable-jobs.md) covers durable job admission and recovery. All peers still share the outer
restart budget. A deadline bounds execution at VM checkpoints. A
timed-out operation may already have made an external change.
