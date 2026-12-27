# Durable jobs

A lost RPC reply leaves the caller unsure whether the server accepted
its job. Give the job a stable ID and save its exact bytes before sending.
After either service restarts, a retry with the same ID and bytes returns
the original receipt until retirement. A different body under that ID is
a conflict. [Retired IDs](#retiring-ids) are permanently closed.

A receipt identifies the job's one-based admission position. It says
nothing about execution. The single-session example records `mk tests`
as data and runs no commands. [Enable a worker](#running-jobs) to record attempts, retry
safe work and check results independently of admission.

## Try it on 9front

Run from the project root. The two halves of the pipe start separate
VMs. The [launcher](../examples/durable_jobs.rc) locks a private directory
for each VM. Use new directory names for a new test.

```rc
mk nervous
c=/tmp/nervous-job-client-$pid
s=/tmp/nervous-job-server-$pid
rc examples/durable_jobs.rc $c init-client
rc examples/durable_jobs.rc $s init-server
@{rc examples/durable_jobs.rc $c submit 45001 <[0=3] >[1=3] >[3=]} |[3=3] rc examples/durable_jobs.rc $s server <[0=3] >[1=3] >[3=]
rc examples/durable_jobs.rc $c status
```

The first receipt is `${'ok, 45001, 1}`. Offline status shows
`${'accepted, 45001, 1}`. Repeat the submission with the same directories
and expect the same receipt. If a connection fails with an operation
pending, reconnect with `resume` in place of `submit 45001`. It needs
no ID or payload. Inspect status before issuing another submission.

For a network deployment supply an authenticated duplex stream on fd 0
and 1. The example expects `client@limb` and `jobs@zombie`. Select the
state directories from trusted endpoint configuration. Each server
journal belongs to one authenticated peer. Each client outbox belongs
to one endpoint. A name sent over a raw pipe does not authenticate a
client. Use a single writer for each file and retain the original state
directories across restarts.

The launcher initializes `jobs.journal` and `jobs.pending` on the
server and `job.outbox` and `job.pending` on the client. To upgrade an
earlier M45 directory, stop its sole writer and use `touch jobs.pending`
in the server directory or `touch job.pending` in the client directory.
Keep the existing logs. Missing files prevent startup.

## Keeping a writer online

Use a resident owner when accepted work should continue after a disconnect.
The [example](../examples/durable_jobs.nv) calls `jobservice.start` once.
It keeps the writer, journal, worker and queue in one VM for the lifetime
of the service. `jobgateway.serve(files, writer)` attaches successive
authenticated streams to that writer. The original `jobservice.listen`
still owns one connection, drains the active attempt and stops.

The resident example runs a fixed square operation on an unsigned
16-bit number. The server classifies it as idempotent, allows 33
outstanding jobs and gives each attempt five seconds. Use a separate
state directory from the receipt-only example. No command text runs.

### Launch on zombie

Use the [M33 receiver and key provisioning](../milestones/33-authenticated-streams.md#deploy-a-persistent-endpoint-on-zombie).
Run as the service account on zombie with private, absolute paths to the
receiver, its host key and the authorized client pins. Use the same pins
and host thumbprints as for the one-shot service. Pick a free port.
Compile the example in the project root and initialize the state once.

```rc
mk nervous
root=`{pwd}
state=$home/square-jobs
keys=$home/private/jobs
receiver=$home/bin/amd64/nvssh-accept
rc examples/durable_jobs.rc $state init-server
./nervous -L lib -c examples/durable_jobs.nv >$state/service.nvb
```

Start the following command from a persistent local session on zombie.
On restart reuse the same directory and files. Keep the command attached
to a service manager or local console independent of the remote client.

```rc
cd $state
lock jobs.lock /bin/rc $root/examples/jobhost.rc tcp!192.168.1.6!17046 $receiver $keys/host.pem $keys/client.pins $root/examples/jobgate.rc /bin/aux/listen1 $root/nervous -D -X service.nvb resident
```

[Jobhost](../examples/jobhost.rc) launches a trusted `listen1 -p 1` and
the resident VM under the same private namespace. The listener reads
the configured key material for each SSH connection via `nvssh-accept`.
Only the fixed [gate command](../examples/jobgate.rc) runs on successful
authentication. It posts the receiver's input and output to a fresh
leased directory under a private 9front service board. The gate sends
the numeric directory name over a private pipe. No network client can
choose a local path, executable, peer label or state directory.

The [gateway](../lib/jobgateway.nv) opens these handles in a new
`node.stream` session. The gate waits for a one-byte completion signal
or SSH interruption. Closing its lease removes all three posts.
The next session gets fresh handles and proxies. The writer keeps
dispatching from the same FIFO while nobody is connected.

This version serves **one authenticated identity, one connection at a
time**. Pins for different keys must belong to the same logical client.
There is no automatic restart of the listener or VM. A long-running
connection can occupy the one session slot. The [recovery rules](#running-jobs)
still apply if the owner VM itself exits.

### Submit and fetch from limb

Use the M33 pinned SSH client with the enrolled client key available
to factotum. Set `ssh` to its absolute path and `pin` to the trusted
host thumbprint file. From the project root on limb, initialize a new
outbox once. Each invocation of `jobs` makes a separate connection.

```rc
client=$home/square-client
rc examples/durable_jobs.rc $client init-client
fn jobs {
    @{rc examples/durable_jobs.rc $client $* <[0=3] >[1=3] >[3=]} |[3=3] $ssh -R -T 0 -t $pin -u client@limb tcp!192.168.1.6!17046 nervous <[0=3] >[1=3] >[3=]
}
jobs square 50 12
jobs square 51 19
jobs result 50
jobs result 51
```

The first square submission returns `${'ok, 50, 1}` on a new journal.
After completion the results are `${'done, 1, 144}` and
`${'done, 1, 361}`. If a job is still queued or running, query it again.
Use `jobs resume` after losing a submission reply. Local `status` still
reports the outbox state only.

For another authenticated transport, call
`jobservice.attach(files, writer, input, output)` with the trusted
stream paths. It waits for that session to end. Handshake errors return
to the caller. The owner retains its original monitor and can stop
the writer with `jobservice.stop(writer, watch)`.
[Disconnect and reconnect regression](../milestones/46-resident-jobs.md)

## Paired builds from limb

Forge is the primary ARM64 worker. Zombie supplies native AMD64 coverage.
From the checkout on limb, choose a fresh positive ID (at most 2147483647)
above the IDs already used on **both** workers. This includes single-worker
Forge builds and squares. Replace 12 with that ID.

```rc
cd /usr/dave/work/nervous
buildpair submit 12
```

By default the [snapshot](../queue/snapshot.rc) comes from Git HEAD.
To overlay reviewed working files, list their project-relative paths in
the same submission, for example `buildpair submit 12 lib/sched.c`.
The operator controls the archive. Its build and tests run as the worker
account. Stage trusted code only.

Look for two receipts with the same ID. Their serial numbers can differ.
You can close the session once both arrive. Later, reconnect and run

```rc
buildpair status 12
buildpair collect 12
```

Read `/usr/dave/lib/forge/pairs/12/forge/log` and the adjacent
`zombie/log`. Each result includes the summary, revision, digest and
timing samples. Collection checks the architecture, archive, first-attempt
RPC result and log. It saves ready results even if the other host is
unreachable or unfinished. Repeat collection later. A failed suite returns
a failing status and retains the log.

Submission is independent on each host. After a partial submission or
a lost reply, run `buildpair resume 12`. It reuses the same snapshot,
skips local receipts and consults the per-worker outbox before retrying.
Resolve a different pending request first. An uncertain build needs
inspection on its host. Automatic retries of a crashed build are disabled.

### Deployment

The [launcher](../queue/buildpair) serializes [paired commands](../queue/pair.rc)
on limb. The current deployment uses `/usr/dave/lib/forge` with the existing
Forge client, a separate `amd64` outbox, `pair.lock`, `pair.rc`,
`transfer.rc` and `pair.nvb`. Compile the [worker](../queue/forge.nv)
on limb with `./nervous -L lib -c queue/forge.nv >pair.nvb`. The same
bytecode supplies the AMD64 client entries and zombie's `worker.nvb`.
Preserve the outboxes, pending files, locks, journals and job directories
when updating a deployment.

Forge uses its pinned SSH service. Zombie uses authenticated rcpu for the
[gate](../examples/jobgate.rc) and the [owner launcher](../queue/zombie.rc).
The first paired command starts the owner on demand in a detached namespace
under a journal lock. A private srv board connects subsequent sessions.
There is no additional TCP listener on zombie. Both workers use rcpu for
trusted staging and collection. The installed paths, host address and
identity checks are specific to this deployment.

Keep `/usr/dave/forge-jobs` on Forge and `/usr/dave/nervous-build` on
zombie. Zombie needs its native `nervous`, `worker.nvb`, `build.rc`,
`zombie.rc`, `jobgate.rc`, the writer files and directories `builds`,
`board`, `ack` and `offer` with an empty mount point `offer/data1`.
The endpoint serves one authenticated operator at a time. A reboot
requires the next operator connection to start zombie's owner.

[Paired results and offline check](../bench/runs/m46-jobs/paired.md)

## Forge build worker

Run these commands in the Nervous tree on limb. Check the private
Forge tunnel first. Set `id` to a fresh positive integer before running
the commands. Builds and squares share the same ID space.

```rc
cd /usr/dave/work/nervous
forge status
forge stage $id
forge build $id
forge result $id
```

The stage command uses private rcpu to transfer the build inputs from
the current Git HEAD. To test a working change, list the specific
project-relative files after the ID. For instance, use
`forge stage $id lib/sched.c tests/process/timercheck.c`. Check
`/usr/dave/lib/forge/sources/$id/revision` on limb for the base revision
and overlay list. The printed SHA-256 covers the actual compressed tar
archive. Only stage reviewed sources. A build executes their mkfile and
test scripts with the worker's filesystem permissions. Its private
scratch namespace is for cleanup, not a security boundary.

`forge build` uses the M46 authenticated job connection. The response
contains the accepted ID and receipt number. The worker can finish with
both the SSH tunnel and limb offline. If the reply was lost, check
`forge status` and use `forge resume` for a pending submission. Never
assign a different ID to an ambiguous request just to try again.

After reconnecting, run the following on limb.

```rc
forge result $id
forge collect $id
tail /usr/dave/lib/forge/results/$id/log
```

The result includes attempt number, build and suite milliseconds, and
the count of `ok -` lines. A zero time on a failed run can mean that
phase never reached its end marker. Collection uses rcpu for the full
log, summary, timing samples, digest and revision. These files live
under `/usr/dave/forge-jobs/builds/$id` on Forge. The command bridge
and the interactive shell are independent of the job service.

### Execution and recovery

[The example](../queue/forge.nv) admits only the literal build request
and bounded squares. The writer classifies builds as `'once`. A worker
opens a fixed native port with the decimal job ID and waits for its
correlated exit. [The runner](../queue/build.rc) claims that ID once,
checks the local archive digest, and extracts into a fresh workspace.
It clears inherited Nervous test flags, uses the local CPU count for
mk, binds job-local scratch over /tmp, and runs `mk clean`, `mk tests`
and `rc tests/run.rc`. Phase times use local fast ticks and frequency
from /dev/time. They exclude transfer, extraction, cleanup and collection.
A successful suite must also print its final pass marker. Duplicate
submissions return the same receipt. An interrupted driver or a missing
report leaves the outcome uncertain. Investigate that job locally
before deciding whether to start a new one. The 20-minute worker
deadline bounds the callback. Check for remaining native processes if
a driver or its descendants are interrupted.

On Forge the owner launches the saved program with `-D -P -X worker.nvb resident` from its private state directory. On limb the client uses
`-O -D -X client.nvb` from its outbox directory. Both use the same
bytecode, compiled with `./nervous -L lib -c queue/forge.nv`. The
[client command](../queue/forge.rc), [snapshot helper](../queue/snapshot.rc)
and [transfer helper](../queue/transfer.rc) use the installed private
Forge credentials and paths. The standalone square example keeps its SSH listener. The paired
AMD64 build worker uses a separate private rcpu gate. The Forge instance
names its endpoints jobs@forge and client@limb explicitly. Neither the job request nor the result protocol
contains a shell command supplied by the peer.

## Running jobs

Calling `jobservice.start(files)` or `jobservice.listen(files)` keeps the
acceptance-only behavior. To execute jobs, pass two local functions.
For example, this server accepts only a fixed calculation.

```nv
import jobservice;

fn classify("square 12") { 'idempotent }
fn classify(_) { 'reject }

fn server(_, files) {
    jobservice.listen(files, fn(body) { classify(body) },
        fn(job) {
            ${_, _, "square 12"} = job;
            <<(12 * 12):16>>
        })
}
```

The classifier runs in the writer. Keep it cheap and total. It returns
`'idempotent` only when repeating the same operation is safe, `'once`
for a job that must never be retried automatically, or `'reject` for
unsupported work. The client cannot select the policy. The writer
stores it with the original body. A duplicate submission returns the
receipt without classifying or scheduling the job again.

The worker receives `${id, attempt, body}` and returns a nonempty
binary of up to 238 bytes. The first attempt is 1. Keep the meaning of
saved job descriptions stable across upgrades. For an effect deduplicated
by an external system, use the stable job ID as its key across attempts.

The [writer](../lib/jobservice.nv) uses one [pool](pool.md) worker and
a FIFO of accepted jobs. It appends a start before dispatch, serves
requests while the worker runs, and appends the result before exposing
it. Use `jobservice.start(files, classify, work)` and
`jobservice.stop(pid, watch)` for a local service. A clean shutdown waits
for the current callback. Further dispatch resumes on restart.

Query the **server** with
`node.call(session, "jobs", ${"status", id}, 5000000000)`. The client's
offline `jobclient.status(files)` tracks submission only.

| Server state | Meaning |
|---|---|
| `${"accepted", 0, ""}` | Receipt only. These jobs stay inert even if a worker is configured later. |
| `${"queued", 0, ""}` | Accepted for execution and waiting for a worker. |
| `${"running", n, ""}` | Attempt n has a durable start. Its external effects are unknown. |
| `${"done", n, result}` | The writer recorded a result from the worker or resolver. |
| `${"uncertain", n, ""}` | Automatic attempts stopped. Check the effect with the target. |
| `${"not_applied", n, proof}` | The target ruled out the effect. This job stays closed. |

The [recovery rules](../lib/jobstate.nv) apply both when the pool
confirms a worker death and when the service restarts with a start but
no result. An idempotent job gets **one automatic retry**. The second
start consumes that retry even if the VM then exits. A second interruption
or the first interruption of a once-only job leaves it uncertain. An
invalid result also leaves the job uncertain. A client timeout never
triggers worker retry. The worker may already have changed an external
system when it crashes. The journal alone cannot guarantee exactly-once
effects.

## Worker deadlines

Pass a sixth argument to `jobservice.start` or `jobservice.listen` on
the server to bound **each attempt**. For example, this configuration
allows four outstanding jobs and gives each callback one second.

```nv
jobservice.listen(files, classify, work, 'none, 4, 1000000000)
```

The fourth argument is the optional resolver. The duration is a positive
integer in nanoseconds, up to 10^18. Omitting it or passing `'infinity`
keeps the existing unlimited execution time. The server sets this policy
on startup. The client cannot choose or extend the deadline.

The [pool](pool.md#worker-deadlines) arms the worker just before calling
`work`. Queue time is excluded. Time spent computing or waiting inside
`receive` counts. The [runtime](semantics.md#execution-deadlines) faults
the worker with `'deadline_exceeded`. The pool waits for its death before
replacing it. This is a scheduling deadline. Blocking host operations
and garbage collection can delay enforcement.

The writer keeps the slot charged during recovery. It gives an idempotent
job one retry with a fresh deadline. A second expiry or the first expiry
of a once-only job records `"uncertain"` and frees the slot. The next
queued job can run immediately. A client RPC timeout alone does none of
this. An expired worker may have produced an external effect, so use
[reconciliation](#reconciling-uncertain-jobs) before retiring the ID.

During shutdown, the writer waits for the current attempt and records
a final outcome if no retry is available. An eligible retry waits for
the next service startup. Attempt counts and retry eligibility survive
restart. [See the two-host trial](../milestones/45-durable-jobs.md#worker-deadlines).

## Queue limits and compaction

By default, each journal admits **33 outstanding jobs**. One job can run
while 32 wait in FIFO order. Both running and queued jobs occupy a slot.
A retry keeps its slot. Finishing or becoming uncertain releases the slot.
Receipt-only submissions, finished results and unresolved evidence still
take storage. Set a different positive limit as the fifth argument to
`jobservice.start(files, classify, work, resolve, limit)` or
`jobservice.listen(files, classify, work, resolve, limit)`. Pass `'none`
for an unused resolver. A smaller limit on restart preserves admitted work
and blocks new admissions until usage falls below it.

```nv
${'ok, ${'ok, used, limit}} = node.call(session, "jobs", "capacity", 5000000000)
```

When full, the server still recognizes duplicates and conflicts. A fresh
submission returns `${'error, 'busy}` through `jobclient.request` without
a server record or receipt. This settles the outbox intent. Submit the
same ID and body later. If the connection failed before a definite reply,
use `'resume` instead.

### Retiring IDs

Use increasing IDs for a client that compacts. Once results are safely
consumed, the client can relinquish **every numeric ID through a chosen
job ID**, including gaps. This cutoff uses job IDs, not receipt positions.
For example, after consuming jobs 45101 through 45133, call

```nv
${'ok, 45133} = jobclient.compact(files, session, 45133, 10000000000)
```

The client refuses compaction while it has a pending submission. The
writer requires a known job at a new cutoff. It rejects the entire request
with `"unfinished jobs"` if the prefix contains a queued, running or
uncertain job. Resolve uncertain effects first. Receipt-only jobs and
confirmed outcomes can be retired. The authenticated client authorizes
discarding their bodies and results by making this call.

A successful reply carries the current cutoff. It never moves backward.
If the reply is lost, repeat the call. Every ID at or below the cutoff
stays closed across restarts, even with changed bytes. Submitting one
returns `${'error, 'retired}` from the client. Jobs above it keep their
positions, FIFO order, attempt counts and results. New receipts continue
from the lifetime count.

After confirmation the client replaces its outbox with the last settled
submission status, if any. That offline status records the original
submission outcome even if the server has retired its result.
[Run the two-host regression](../milestones/45-durable-jobs.md#bounded-queue-and-compaction).

## Reconciling uncertain jobs

Suppose a worker appends to a ledger and dies before saving its result.
First ask the ledger what happened. A second append could duplicate the
effect. Give `jobservice.start` or `jobservice.listen` a fourth argument,
a trusted read-only function of `${id, attempts, body}`. The client can
request a lookup by ID. Only the server supplies the function and the
original job bytes.

Here the application has a local actor called `ledger` that can look up
a receipt or a definitive cancellation. Use the same client identity
and stable job ID that the worker used for the effect.

```nv
import jobservice;
import rpc;

fn serve(files, classify, work, ledger) {
    jobservice.listen(files, classify, work, fn(job) { check(ledger, job) })
}

fn check(ledger, ${id, _, body}) {
    match rpc.call(ledger, ${'lookup, id}, 2000000000) {
        ${'ok, ${'posted, id, body, receipt}} => ${'applied, receipt};
        ${'ok, ${'voided, id, body, proof}} => ${'not_applied, proof};
        _ => 'unknown
    }
}
```

Call `jobclient.reconcile(session, 45003, 7000000000)` on the client.
It leaves the submission outbox alone and returns `${'ok, state}` or
`${'error, reason}`. The service stores a decision before replying.
Repeating a check for a resolved job returns its saved state even if the
resolver is no longer available. No outcome requeues the job.

| Resolver returns | State after the check |
|---|---|
| `${'applied, result}` | `${"done", n, result}` |
| `${'not_applied, proof}` | `${"not_applied", n, proof}` |
| `'unknown` | `${"uncertain", n, ""}` with no journal change |

A missing record alone is inconclusive. Only return `'not_applied` if
the target rules out **all** attempts, including a late commit. Results
and proofs must be nonempty binaries of at most 238 bytes. The
application decides what evidence to trust.

One monitored actor per writer can check evidence at a time. It has a
[five-second execution deadline](semantics.md#execution-deadlines).
A fault, timeout or malformed decision returns `"reconciliation failed"`
and preserves uncertainty. A competing lookup gets `"reconciliation busy"`.
The writer still handles status calls and worker completions. A client
timeout or disconnect can race a valid decision. Ask again with the same
ID. [See the lost-reply test](../milestones/45-durable-jobs.md#reconciliation).

## Protocol

[The client](../lib/jobclient.nv) calls `jobclient.request(files, session,
action, timeout)`. Use `${'submit, id, body}` or `'resume`. IDs range
from 1 through 2147483647. A job description is a nonempty binary of up
to 238 bytes. A new request while an intent is pending returns
`${'error, 'pending}`. A transport failure leaves the intent pending.
A confirmed ID conflict records `${'conflict, id}` in the outbox. An
unsupported job returns `${'error, 'unsupported}` and records
`${'rejected, id}`. Either closes the pending intent.

[The writer](../lib/jobservice.nv) replays the journal before publishing
the `jobs` service. It serializes reads, duplicate checks and appends.
The table shows service replies inside the transport's `${'ok, reply}`
envelope.

| Request | Service reply |
|---|---|
| `${"submit", id, body}` | `${'ok, id, position}` after a successful append or on an identical retry |
| Same ID with different bytes | `${'error, "job ID conflict"}` |
| `${"lookup", id}` | `${'ok, position, body}` or `${'error, "unknown job"}` |
| `${"status", id}` | `${'ok, ${state, attempts, result}}` or `${'error, "unknown job"}` |
| `${"reconcile", id}` | `${'ok, state}` or an error such as `"unknown job"`, `"not uncertain"` or `"no resolver"` |
| `"capacity"` | `${'ok, used, limit}` for running and queued jobs |
| `${"compact", through}` | `${'ok, cutoff}` on success |
| `"count"` | Lifetime admissions, including retired jobs |

## Recovery boundary

[Job records](../lib/joblog.nv) are 256 bytes. Each contains a four-byte
tag, 32-bit ID, 32-bit position, 16-bit byte count, a zero-padded 238-byte
body and an Adler-32 checksum over the preceding 252 bytes. The server
stores one admission in `jobs.journal` per job. `NVJ1` is inert, `NVJI`
is idempotent and `NVJO` is once-only. `NVJS` stores the one-byte
attempt number. `NVJD` stores the successful result and `NVJU` records
the uncertain attempt number. Only an uncertain job can receive a
single `NVJA` (confirmed result) or `NVJN` (proof of non-application).
A decision preserves the attempt count and leaves the FIFO untouched.
Only admissions advance receipt positions.
Use a worker-enabled service to resume unfinished work. Old readers
cannot open the new record types.

In `job.outbox` an `NVI1` intent precedes the RPC. A matching `NVA1`
confirmation, `NVCF` conflict, `NVJR` rejection, `NVJB` overload reply
or `NVJT` retired reply ends that intent. At most one intent may be
outstanding.

[Checkpoint installation](../lib/jobcheckpoint.nv) uses a separate
staging file per log. The server writes a checksummed `NVQ1` header
with the retired cutoff, lifetime count and retained job count. It copies
the remaining transitions in their original order and seals them with an
`NVQE` record containing the frame count and a rolling checksum. Subsequent
events append after the seal. The client checkpoint is a single `NVQC`
frame. The writer pauses admissions and result recording while it copies
the log. The active worker can keep running.

A complete verified pending image takes precedence over the active log.
It stays intact until replacement finishes. Startup repeats an interrupted
installation, discards a short unfinished stage and refuses a corrupt full
record. Keep each log together with its own pending file. Never delete or
truncate pending files as a recovery step.

Replay rewinds to the beginning of an incomplete final frame so the next
append replaces it. A torn confirmation leaves the intent pending. A
corrupt full frame, duplicate server ID, out-of-order position, illegal
attempt, contradictory decision or invalid client transition stops
recovery. Preserve the files for diagnosis.

A completed file write is the commit point. The regression checks process
restarts on live filesystems. It makes no guarantee about power loss, disk
failure or replication. Compaction is explicit. Leave space for both
copies. Until retirement, the writer indexes all retained jobs in memory
and the client replays its log on each invocation. Without a [worker deadline](#worker-deadlines),
a stuck callback can delay later work and shutdown indefinitely.

[LAN regression and remaining work](../milestones/45-durable-jobs.md)
