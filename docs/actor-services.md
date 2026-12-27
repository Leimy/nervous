# Calling actors

A service owns its state and handles one message at a time. The
[meter](../examples/meter.nv) adds 42, reads the value and stops.
Run it from the repository root.

```rc
./nervous -L lib -r examples/meter.nv main
```

The caller imports `rpc` and `server`. Use `-L lib` when compiling the
example to find these modules. The earlier [RPC example](../examples/rpc.nv)
is a standalone demonstration of selective receive.

```nv
child = spawn_monitor start(self);
${'ok, meter, watch} = server.await_ready(child);
server.cast(meter, ${'add, 42});
${'ok, value} = rpc.call(meter, 'read, 1000000000);
${'ok, 'ok} = rpc.call(meter, 'stop, 1000000000);
receive { ${'down, watch, meter, 'normal, 'none} => value }
```

## Local calls and timeouts

`rpc.call(pid, request, timeout)` waits for one reply. Supply a duration
in nanoseconds or `'infinity`. The normal duration limit is 10^18 ns.
A zero duration sends the request and performs one mailbox scan. Use
a positive duration if the service needs time to run.

| Result | Meaning |
|---|---|
| `${'ok, value}` | The server replied. The value can itself be an application error. |
| `${'error, 'timeout}` | No reply or target exit was available when the wait expired. |
| `${'error, ${'down, kind, detail}}` | The target stopped before replying or was already gone. |
| `${'error, ${'waiter, kind, detail}}` | The private reply actor stopped without delivering an outcome. |
| `${'error, 'calling_self}` | A synchronous call to the current actor would deadlock. |
| `${'error, 'bad_pid}` or `${'error, 'bad_timeout}` | The library rejected an invalid argument before sending. |

The [monitor outcomes](semantics.md#local-process-monitors) distinguish a
normal return without a reply, a fault, an explicit exit and a stale PID.
An independent caller watch stays active. A reply followed by the server's
exit can therefore give you both a successful call and a separate down notice.

**Timeout ends the wait. The operation may still run.** The clock starts
at the private actor's receive after sending. The usual receive scan and
scheduling rules apply. There is no automatic retry. For a write whose
outcome is unknown, check its status or reuse a durable operation ID
with a service that recognizes it. See the [counter recovery example](../bench/counter-recovery/README.md#automatic-local-restart).

Each call creates a monitored reply actor. It watches the service and
caller, sends the request with its own address and a fresh reference,
then forwards one outcome. The caller consumes its matching monitor
notice before returning. Other mailbox messages stay in order. Late
or duplicate replies die with the private mailbox. This costs an actor
and extra message copies per outstanding call. VM limits on spawning,
monitors and message sizes still apply.

## Writing a service

Call `server.ready(parent)` once after successful initialization. Pass
the original pair from `spawn_monitor` to `server.await_ready`. It waits
for readiness or failure, returning `${'ok, pid, watch}` or
`${'error, ${'down, kind, detail}}`. This direct startup wait has no time limit.
The service can monitor its owner, as the meter does, to stop when the
owner dies. For a startup deadline or a restart budget use [one-for-one supervision](supervision.md).

Use `match server.next()` inside a tail-recursive function. The function
arguments are the service state. `server.next(timeout)` adds an idle
timeout with ordinary receive semantics. Each call consumes the next
message, so explicitly handle unrelated messages you need.

| Event | Handling |
|---|---|
| `${'call, from, request}` | Use `server.reply(from, value)` once. Keep the address opaque. |
| `${'cast, message}` | Sent by `server.cast(pid, message)`. No reply is expected. |
| `${'info, other}` | Ordinary messages, including monitor notifications and malformed envelopes. |
| `'timeout` | The timed receive found no message. |

A cast returns `'ok` after the send even if the PID was stale. Use a call
for confirmation. A service can delegate a slow operation by handing
`from` to another local actor and continuing its loop. If the original
service exits before the answer, its down notice can win. Avoid cycles
of synchronous calls. Rejecting self-calls only catches the simplest cycle.
The application defines stop requests and cleanup.

## Local protocol and scope

The local call envelope is `${'call, reply_pid, ref, request}` and the
answer is `${ref, value}`. The reply PID identifies the temporary address,
so do not use it as a persistent client identity or authorization token.

For trusted one-reply protocols, `rpc.request(pid, tag, message)`
sends `${tag, self, ref, message}` from the actual caller. It waits
without a timeout and cleans up its own monitor, including a down
notice that raced with a reply. This cheaper path assumes exactly one
reply and provides no duplicate isolation. The node manager, directory
lookup and 9P backend use it to retain their existing request shapes
and public error conventions.

These envelopes contain local PIDs and references. Do not send them
through a raw node proxy. [Node sessions](distribution.md) have a
separate wire protocol and their own failure semantics.

The call, cast and deferred reply conventions borrow from
[OTP gen_server](https://www.erlang.org/doc/apps/stdlib/gen_server.html).
Nervous keeps the application loop explicit and reports expected call
failures as values. Modern OTP uses process aliases to discard late
replies. The private actor implements that property with the primitives
already available in Nervous.

## Named-node calls

Use `node.call(session, name, request, timeout)` for a single reply from
a named service. Import `node` and pass a session opened on an
[authenticated stream](../milestones/33-authenticated-streams.md#connect-an-actor-service).
The launcher must pin both SSH identities and configure the expected node
names locally. The stream handshake checks those names. Nervous cannot
verify the provenance of arbitrary file descriptors. Calls over direct TCP
sessions from `node.connect` return `${'error, 'stream_required}`.

```nv
${'ok, s} = node.stream(files, "/fd/0", "/fd/1", "client@limb", "jobs@zombie", []);
node.call(s, "counter", ${"add", 5}, 1000000000)
```

On zombie, reverse the names and export `[${"counter", pid}]`. The
[example counter](../tests/io/node-stream.nv) handles an ordinary
`${'remote, channel, ${"add", amount}}` message and sends the answer
with `channel ! value`. Reserve that channel for the reply. The first
message wins, including an application error. Requests and answers use
the existing node codec and 4,000-byte encoded payload limit. Use binary
tags for application messages. Local PIDs and references stay local.

By default each call opens a fresh channel. Its number
correlates the reply, even when other calls finish first. The session
has eight slots shared with lookups and watches. For repeated exchanges
where the application already handles correlation, `node.lookup` can
keep a channel open and avoid an extra round trip per request.

One wait covers service lookup and reply. Pass nanoseconds from 0 to
10^18 or `'infinity`. A zero wait can expire during lookup. The private
reply actor exits on completion, timeout or caller death. The session
then releases its slot asynchronously. Late replies cannot satisfy a
later call or enter the caller's mailbox.

| Result | Meaning |
|---|---|
| `${'ok, answer}` | First response from the service. |
| `${'error, 'timeout}` | The wait expired. A request already sent may still run. |
| `${'error, 'noconnection}` | The session was lost or already dead. |
| `${'error, ${'remote_down, kind}}` | The peer reported a service exit. `'noproc` also covers an absent name. |
| `${'error, 'busy}` | Either endpoint had no free channel. |
| `${'error, 'channel_closed}` | The channel closed without a confirmed service exit. |

Invalid names, durations and unsupported wire values return local errors
such as `'bad_name`, `'bad_timeout` and `'unsupported_message` inside
the error tuple. There is no automatic replay or redial. After losing
contact, establish a fresh authenticated session. For a mutation like
`"add"`, check the outcome or use a durable operation ID before retrying.
A fresh SSH connection can start a fresh server VM.

### Persistent RPC channels

When both peers run the channel extension, resolve a service once and
keep its route for repeated calls. The remote service still receives
the ordinary `${'remote, reply_pid, request}` and replies once to that
PID. Use an authenticated stream and the exported service name.

```nv
${'ok, ch} = node.channel(s, "durable", 5000000000);
${'ok, ${value, version}} = node.call(ch, "durable", "read", 1000000000);
${'ok, ${next, revision}} = node.call(ch, "durable", "read", 1000000000);
'ok = node.close_channel(ch)
```

Each handle is bound to the resolved actor and the original name.
Opening and each subsequent call have separate timeouts. One request
may be in flight per channel. An overlapping call returns `'busy`.
Use separate handles for independent client actors. Pass a handle
opened on "durable" in place of the session in `counterclient.call`.
The actor opening the channel must stay alive. Explicit close, owner
exit, service death or disconnect ends the route. The session releases
the slot asynchronously. Open a fresh handle after reconnecting.

Each invocation gets a sequence number and a disposable reply address.
A timeout or caller exit abandons that reply. Late or duplicate answers
cannot satisfy a newer call. The remote service may already have
committed the request. Retain the operation ID and resume a pending
write. The channel sequence only correlates replies within this
connection.

A persistent channel occupies one of the eight slots even when idle.
Leave space for other users of a shared connection. Use ordinary
`node.call(s, ...)` with older peers. The stream has no negotiation
for the new `rpc` open frame and older receivers can disconnect on it.
[Paired measurements](../bench/runs/m41-channels/README.md)

## Durable job submission

[Keep the writer online](jobs.md#keeping-a-writer-online) when the queue must keep running after disconnect. Each new authenticated stream gets its own session and exports the same actor.

[Job acceptance](jobs.md) uses the same named RPC and file capabilities as the counter. The client persists one pending job. The writer returns the original receipt on an identical retry and rejects conflicting bytes. [Enable a worker](jobs.md#running-jobs) to retry an interrupted idempotent job once or record an uncertain outcome. Use a [per-attempt deadline](jobs.md#worker-deadlines) to keep a stuck callback from blocking the queue. Query the service for results separately from the client outbox. [Reconcile uncertain effects](jobs.md#reconciling-uncertain-jobs) with a read-only server callback. [Set a queue limit and compact](jobs.md#queue-limits-and-compaction) once the client has consumed results.

## A durable distributed counter

The [example](../examples/durable_counter.nv) exports `"durable"` on an
authenticated session. Each client needs a stable client number and a
sequence number it has never used for a different operation. The [client launcher](../examples/durable_client.rc) takes an exclusive
lock on the local state directory. The [client module](../lib/counterclient.nv)
saves the next request in `client.outbox` before sending it. Use one
directory per client and logical counter. The server authenticates the
peer independently of the ID in the request.

```nv
${'ok, 'ok} = counterclient.run(files, s, ${'add, 1}, 5000000000);
${'ok, ${value, version}} = node.call(s, "durable", "read", 5000000000)
```

The outer `'ok` reports a reply. The inner `'ok` acknowledges the recorded
operation. Until retirement, an identical retry returns the original outcome. A different
delta for the same ID returns `${'ok, ${'error, "operation ID conflict"}}`.
Read returns the current value and version. Only a successful new update
advances the version. The client number ranges from 1 to 2147483647,
the sequence from 1 to 4294967295. Allocate client numbers by agreement.
They are application data, not credentials.

After a timeout, disconnect or `"unknown outcome"`, check local status.
A pending operation blocks new adds and compaction. Reconnect to the same logical
counter and call `counterclient.run(files, s, 'resume, 5000000000)`.
The outbox supplies the client, sequence and signed amount. Repeat this
step if the retry also loses its reply. A conflict requires investigation.
Never clear the outbox to bypass a pending write.

| Outbox status | Next step |
|---|---|
| `${'ready, client, 0, 'none}` | Initialized. The first add uses sequence 1. |
| `${'pending, client, seq, delta}` | Resume that request. A new add returns `${'error, 'pending}`. |
| `${'ready, client, seq, outcome}` | The outcome is `'ok` or `'overflow`. A new add uses the next sequence. A redundant resume returns `${'error, 'nothing_pending}`. |

Each initialization, intent or result occupies a 25-byte checksummed
record. On startup the client checks the order, IDs and checksums. A
partial final record is overwritten on the next append. A partial
acknowledgment leaves the request pending. A corrupt complete record
halts replay.

[The service](../lib/counterservice.nv) exports a stable supervisor PID.
It serializes local calls to a single writer and allows two replacements
per ten seconds. Each writer rebuilds the value and receipts before
signaling readiness. [The shared counter logic](../lib/counterstate.nv)
uses the 9P counter's existing checksummed journal. An add and its ID
occupy one 25-byte record. The writer completes the append before it
replies. This covers service restarts with the same files. There is no
replication, power-loss guarantee or general exactly-once RPC.

### Retiring acknowledged operations

By default, before a new add the client retires the previous recorded
outcome, including an overflow. To retire the last one without issuing
a new write, use the same authenticated stream and run
`rc examples/durable_client.rc /usr/dave/limb-outbox compact`.
From Nervous use `counterclient.run(files, s, 'compact, 5000000000)`.
The client derives the sequence from its journal. No caller-supplied
cutoff is needed.

1. Limb sends `${"done", client, seq}` only for a result already on disk.
   Zombie checks that there are no gaps, replaces those receipts with
   the highest retired sequence for that client and seals a checkpoint
   before replying. Repeating an earlier retirement is harmless.
2. Limb writes its latest client, sequence and outcome to
   `client.pending` and replaces `client.outbox`. On restart a complete
   staged record finishes installation. An incomplete one leaves the
   old outbox authoritative.
3. Zombie returns `${'ok, ${'error, "operation ID retired"}}` for an old
   add, even after restart. It cannot return the original result once
   it has discarded the individual receipt. The client still knows
   the outcome of its last confirmed operation.

If retirement loses its reply, the client keeps the acknowledged log
and reports `${'error, ${'retirement, reason}}`. Retry `compact` or
the requested new add on the same logical counter. That new add has
not been issued yet. A pending write instead needs `resume`. Each
RPC has its own timeout.

With the default settings, the outbox holds at most three 25-byte records
after migration, or one after explicit compaction. The server retains
one prefix and at most one live receipt per client. A single-client
checkpoint is 51 bytes, plus 25 bytes after the next add. Temporary
staging files require extra space. Storage still grows with distinct
client numbers. Each retirement costs another call and a server
checkpoint, so this example favors a tight space bound over throughput.

Use sequential IDs starting at 1. With the default service, raw RPC
users must retire an add before issuing the next sequence. The launcher
accepts older append-only outboxes and creates the staging file if
missing. Older clients cannot read compacted outboxes.
Only trusted clients should share this service. The server cannot verify
that a peer saved its result or owns the client number it supplied.

### Batching retirements

A long-lived client can amortize the extra RPC and checkpoint. Choose a
window between 1 and 32 and configure the service first. The existing
launchers, `counterservice.start` and `counterclient.run` still use 1.
The service owner on zombie can start a writer with an eight-write limit.

```nv
${service, watch, _} = counterservice.start_batch(files, 8);
```

On limb, use the same window with a locked, initialized outbox and
an authenticated session.

```nv
counterclient.run_batch(files, s, action, 5000000000, 8)
```

The client still waits for a definitive result and records it before
starting another write. Only retirement is batched. After eight settled
adds the ninth first retires all eight. Use `'compact` to drain a partial
batch, or `'resume` after losing a write reply. A pending intent blocks
compaction. Keep one client number per writer and use a client window
no larger than the server limit. If a smaller limit blocks an already
logged intent, resume with window 1 to retire its confirmed predecessors.
Existing receipts can still be replayed after lowering the limit.

For a single client starting from a checkpoint, the full-window outbox
uses `25 + 50 * window` bytes and the server journal uses
`51 + 25 * window` bytes. Each explicit drain returns them to 25 and
51 bytes. Larger windows also make each reopen replay more local
records. See the [limb to zombie measurements](../bench/runs/m41-retirement/README.md).

### Keeping the outbox open

For a stream of requests, start one [counter client actor](../lib/counterclient.nv)
per initialized outbox. Hold the directory's client lock for the whole
lifetime of that actor. Never run the one-shot client or start a second
actor against the same files while it is alive.

```nv
${'ok, client, watch} = counterclient.start(files, 8);
${'ready, _, _, _} = counterclient.inspect(client);
${'ok, 'ok} = counterclient.call(client, s, ${'add, 1}, 5000000000);
${'ok, 'ok} = counterclient.call(client, s, 'compact, 5000000000);
'ok = counterclient.stop(client, watch)
```

This example assumes a ready outbox and drains a partial batch before
stopping. For sustained traffic, repeat the add and let the window
trigger retirement. Stop closes the file without retiring any receipts.

Startup completes staged recovery and replays the outbox before
reporting readiness. Invalid records fail startup. The actor serializes
local callers and keeps the open file, current state and checkpoint
sequence in memory. It writes each intent before sending the add and
each definitive outcome before replying. Compaction reopens the
replacement file. The wire protocol and file format are unchanged.

If `inspect` returns `${'pending, id, seq, delta}`, use
`counterclient.call(client, fresh, 'resume, 5000000000)` on a session
to the same logical counter. A pending intent blocks adds and compaction.
After a client failure, start a fresh actor on the same files and inspect
it before deciding what to do. A lost local reply can leave an already
recorded result. Check the sequence before submitting another add.

The timeout applies to each remote call. A local caller waits in the
actor's queue and then waits for the reply or actor exit. The starter
owns the monitor and calls `stop`. On owner loss the actor closes the
outbox when it processes the exit notification. Use a finite timeout so
a stalled remote operation can finish. See the [paired measurements](../bench/runs/m41-outbox/README.md).

### Pipelining independent writes

Use several client actors on the same authenticated session when the
updates may arrive in any order. Give each actor its own permanent
client ID and outbox. The server still has one supervised writer.
There is at most one unresolved intent per client. Each client keeps
its own retirement prefix. The session has eight channels, shared with
other calls and monitors.

Hold one exclusive lock on the whole client directory. For client 17,
create an empty `17.client.outbox` once, then initialize its named files.

```nv
box = counterclient.named(files, 17);
'ok = counterclient.init(box, 17)
```

On every start, including after a disconnect, use the same ID and
files. Never reinitialize to retry. A named outbox checks the ID in
both the log and any staged checkpoint. The staging path for client
17 is `17.client.pending`. Plain file capabilities retain their old
paths.

```nv
box = counterclient.named(files, 17);
${'ok, pid, watch} = counterclient.start(box, 32);
counterclient.inspect(pid)
```

Configure the remote service for the same window. Spawn a caller per
active client and use `counterclient.call` with the shared session.
The [pipeline example](../bench/pipeline.nv) bounds active callers
and refills a slot as each worker finishes. Use `'resume` for each
pending intent, including one that encountered a busy channel. Inspect
each client separately after a failure. A disconnect can leave any
subset committed. This arrangement provides no cross-client ordering
or transaction. Keep dependent writes on one sequence.

Allow spare file handles for checkpoint staging. The example opens
eight outboxes and drains them serially. [Measurements and limits](../bench/runs/m41-pipeline/README.md)

### Grouped retirement

After all add workers have joined, the owner that started the outbox
actors can retire one to eight distinct clients together. Pass a
proper list of their PIDs and one idle channel bound to the same
durable counter, or a session with a free slot.

```nv
${'ok, 'ok} = counterclient.compact_group(clients, channel, 5000000000)
```

Keep the directory lock and pause new submissions until this finishes.
Every member needs a recorded result. Resume any pending intent first.
The RPC timeout covers the remote request. The local checks and file
operations wait for completion. Single-client retirement and automatic
retirement at the batch limit still work as before.

The library sends one `done_group` request containing consecutive
pairs of unsigned 32-bit client IDs and sequence cutoffs in network
order. The writer validates every prefix against a tentative receipt
map before installing a single NVS3 snapshot. An invalid member,
a duplicate ID or a missing receipt rejects the entire group.
An already retired prefix is harmless. If every cutoff is old,
the writer acknowledges without rewriting the journal.

Only after the acknowledgment does each actor replace its own outbox,
one at a time. If a cursor changed, the actor refuses to truncate it.
A timeout or disconnect leaves the remote outcome unknown. Reopen the
same outboxes after a restart, reconnect and repeat the group. A mix
of compacted and uncompacted logs is safe to retry. The single
checkpoint covers server retirement only. Adds remain independent
and each local installation can recover separately.

Use the existing individual `'compact` calls with older servers.
[Paired benchmark and recovery checks](../bench/runs/m41-group/README.md)

### Run the example

Run `mk` on both hosts. Use the [pinned SSH launcher](../milestones/33-authenticated-streams.md#reproduce)
with one private state directory on zombie. The receiver's fixed backend
command should run from the project root. For example, with a precreated
directory `/usr/dave/counter-state`, use the following command.

```rc
rc examples/durable_counter.rc /usr/dave/counter-state
```

The launcher takes `counter.lock` and initializes missing journal files
without truncating existing state. Keep a single backend active per
directory. The lock is held for the connection lifetime. On limb, initialize a fresh
directory once. Both `init` and `status` run offline.

```rc
rc examples/durable_client.rc /usr/dave/limb-outbox init 73
rc examples/durable_client.rc /usr/dave/limb-outbox status
```

Run `rc examples/durable_client.rc /usr/dave/limb-outbox add 1` with
the authenticated duplex stream on descriptors 0 and 1. If status shows
a pending operation, use `rc examples/durable_client.rc /usr/dave/limb-outbox resume`
on the next connection. Running `add 1` after success requests another
increment. The launcher prints the RPC result on stderr.

For a local smoke test, use fresh directories and a duplex pipe. Expect
`${'ok, 'ok}` and then `${'ready, 73, 1, 'ok}`. Use the [LAN regression](../milestones/41-actor-services.md#restarting-both-vms)
for authentication and TCP loss.

```rc
state=/tmp/nervous-counter-demo-$pid
mkdir $state
rc examples/durable_client.rc $state/client init 73
@{rc examples/durable_client.rc $state/client add 1 <[0=3] >[1=3] >[3=]} |[3=3] rc examples/durable_counter.rc $state <[0=3] >[1=3] >[3=]
rc examples/durable_client.rc $state/client status
@{rc examples/durable_client.rc $state/client compact <[0=3] >[1=3] >[3=]} |[3=3] rc examples/durable_counter.rc $state <[0=3] >[1=3] >[3=]
wc -c $state/client/client.outbox $state/counter.journal
```
