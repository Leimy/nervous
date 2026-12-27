# M45 Durable distributed jobs

Recovery checks passed. [M46](46-resident-jobs.md) separates the writer from each client session. Stable receipts survive lost acknowledgements. An optional
worker runs known jobs with configurable deadlines and recovers
interrupted attempts. A trusted
resolver checks uncertain effects against the target system.
[Protocol and example](../docs/jobs.md) · [LAN log](../bench/runs/m45-jobs/acceptance.txt)

## Lost acknowledgement across two restarts

1. Limb durably records intent for job 45001 with the body `mk tests`.
   Zombie writes one acceptance at position 1. A test-only relay waits
   for the actual receipt from the writer and withholds it.
2. A second RPC confirms the relay is holding the reply. Verify limb's
   intent file and the live backend before hanging up the test TCP
   connection. The original caller must see `'noconnection`.
3. Wait for the client to exit, audit the remote workers and save a copy
   of zombie's single 256-byte record. Start fresh processes on both
   sides with only their persistent state.
4. The client must find its pending ID and payload without command-line
   arguments. Check count 1 and the original payload on zombie before
   retry. Refuse a different pending submission. Resume the original,
   recover receipt 1, reject conflicting bytes under the same ID, and
   check count and payload again.
5. Audit the second session and compare the journal byte for byte on
   zombie. Reopen the client outbox and confirm the accepted receipt.
   Both receiver audits must show zero workers and zero Broken processes.

The [fixture](../tests/io/job-stream.nv) passed between limb (arm64) and
zombie (amd64). The [local driver](../tests/io/jobs.rc) repeats the
scenario from source and saved bytecode, tears a client confirmation
and a server append, verifies a distinct second job, and requires startup
to fail on corruption or duplicate on-disk IDs.

## Interrupted workers

The service records an execution policy at admission. The trusted
classifier selects idempotent or once-only work. One [M44 worker](44-bounded-services.md)
runs at a time. The writer records a start before each attempt and
commits the result separately. An unpaired start after service restart
uses the same recovery rules as a confirmed worker death.

[Two-host evidence](../bench/runs/m45-jobs/interrupted.txt) comes from
a separate directory and two new sessions. For each attempt an observer
on zombie receives the actual worker PID, opens the journal independently
and verifies the expected start at EOF while the callback is blocked.
It writes one witness byte before releasing the worker. On the first
attempt of each job it triggers division by zero and waits for the
matching monitored fault.

| Job | Policy | Observed outcome |
|---|---|---|
| 45002, square 12 | Idempotent | The replacement PID differs. Attempt 2 returned 144. |
| 45003, append | Once only | The worker appended one receipt to the target. Attempt 1 ended uncertain. |

The witness bytes were `IRO` (initial, retry, once). The journal held
seven 256-byte frames for two admissions, three starts, one result
and one uncertain outcome. Fresh VMs retrieved both outcomes, repeated
both submissions, and rejected a changed body. Zombie compared all
1,792 bytes with its snapshot. Neither a new classifier nor a duplicate
submission revived either job. Both receiver audits were clean.

Local tests also seed incomplete executions on disk, exhaust the retry
on a second fault, reject an illegal retry and preserve inert receipts.
With a callback blocked they check duplicate admission and live status,
then verify the next queued job finishes after the first becomes
uncertain.

## Reconciliation

[Check an uncertain job](../docs/jobs.md#reconciling-uncertain-jobs)
by ID. A server-side lookup can confirm a result or rule out the
effect. A missing receipt, failure or timeout leaves the job uncertain.
Neither outcome authorizes another execution.

The [LAN regression](../bench/runs/m45-jobs/reconciliation.txt) follows
45003 through two more sessions.

1. Before the worker fault the callback appended
   `45003:append:receipt-91` to a separate target file. The observer's
   `IRO` trace counts attempts independently. The job journal still says
   uncertain after the first restart.
2. Limb requests reconciliation. Zombie reads the target, matches the ID
   and body, and appends a single result frame. A relay verifies
   `${"done", 1, "receipt-91"}` with the writer and holds the RPC reply.
   Only then does the driver hang up the TCP connection. Limb gets
   `'noconnection`. The client outbox is unchanged.
3. Restart both VMs with no resolver. Read the result, repeat the check,
   resubmit 45003 and reject a client-supplied decision. The original
   receipt is still 2. Zombie compares all eight journal frames (2,048
   bytes) and the single target receipt byte for byte. Both receiver
   audits show zero remaining workers and zero Broken processes.

Local tests exercise a definitive negative while a different job runs,
reopen the journal and reject a contradictory decision. They also cover
inconclusive reads, malformed evidence, faults, explicit exits, competing
checks, a torn frame, a client timeout during shutdown and the real
five-second lookup deadline.

## Bounded queue and compaction

The [LAN trial](../bench/runs/m45-jobs/queue.txt) uses a fresh journal
and the [default limit of 33](../docs/jobs.md#queue-limits-and-compaction).
A separate actor on zombie records every invocation and holds the first
worker. The client fills the remaining 32 places. Job 45134 gets a
definite busy reply, lookup finds nothing, and the count remains 33.
A duplicate still gets receipt 2 and changed bytes still conflict. The
observer checks EOF after exactly 33 admissions and one start.

After the queue drains, retrying 45134 gets receipt 34. Hold that worker
and queue 45135. A cutoff through 45134 fails. Compact through 45133
instead. The writer still reports one running job and one waiting job.
The observer verifies a five-frame checkpoint before releasing the worker.
All 35 callbacks ran once in admission order.

| Checkpoint | Before, from frame counts | Immediately after |
|---|---:|---:|
| Zombie journal | 102 frames, 26,112 bytes | 5 frames, 1,280 bytes |
| Limb outbox | 72 frames, 18,432 bytes | 1 frame, 256 bytes |

After both jobs finish zombie has eight frames (2,048 bytes). Restart
both VMs. Verify receipt 35 offline, repeat compaction, reject all 33
old IDs and a changed body, and recover the retained receipt and result.
Only the fresh job adds three frames. It receives position 36. Both
audits show zero remaining workers and zero Broken processes.

The local driver repeats the queue trials from source and saved bytecode.
It also checks a two-slot configuration, a pending client, an uncertain
job, out-of-order IDs, gaps in the retired prefix, repeated compaction,
an incomplete stage, a missing seal and interrupted replacement of both
logs. A verified pending image restores the active file byte for byte.

## Worker deadlines

The [deadline trial](../bench/runs/m45-jobs/deadlines.txt) uses four
outstanding jobs and a [one-second deadline per attempt](../docs/jobs.md#worker-deadlines)
on zombie. Its observer monitors each worker before telling it to block,
spin or finish. No release message exists for a blocked attempt. The
observer requires four matching `'fault, 'deadline_exceeded` notifications
and checks that expired workers are replaced.

| Job | Server policy | Observed outcome |
|---|---|---|
| 45201 | Idempotent | Blocked in `receive` once. The replacement completed attempt 2. |
| 45202 | Once only | Blocked in `receive`. Uncertain after attempt 1. |
| 45203 | Idempotent | Spun on CPU twice. Uncertain after attempt 2 exhausted the retry. |
| 45204 | Once only | Observed queued, then completed on attempt 1 in the same VM. |

The observer's six marks `IROABQ` cover the initial attempt, successful
retry, once-only stall, two CPU stalls and the queued job. Limb checked
all four outcomes and zero occupied slots before disconnect. Compaction
refused to retire the unresolved effects. Fresh client and server VMs
rechecked the results and resubmitted both uncertain IDs under a new
classifier. Zombie compared all 14 journal frames (3,584 bytes) with the
original snapshot. Both receiver audits were clean.

The local driver repeats the trial from source and saved bytecode and
rejects invalid deadlines. It also stops a service inside a once-only
callback, waits for the deadline fault and reads the uncertainty record
directly from disk before any restart.

All 590 ordinary checks on limb and the full limb-to-zombie regression
passed. The focused local driver also passed under GC stress.

## Reproduction

From the project root on limb, supply an absolute path to the existing
[M33 test receiver](33-authenticated-streams.md). The default LAN run
also includes this scenario. The focused option runs just the job trials.

```rc
mk nervous
rc tests/io/jobs.rc `{pwd} /tmp/nervous-jobs-$pid
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -jobs
```

## Remaining work

The client still chooses when to retire consumed results. One
unresolved job can hold back the cutoff. A retention policy for
long-lived clients remains open.
