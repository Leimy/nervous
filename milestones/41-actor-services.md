# M41 Actor service library

The first step adds [rpc and server](../docs/actor-services.md) as
ordinary Nervous modules. The [meter](../examples/meter.nv) is the
smallest complete example. The node directory uses the server loop,
and the node manager, session lookup and 9P backend share monitored
request handling. No VM, bytecode or wire format change is required.

## Acceptance on limb

Build with `mk tests` and run `rc tests/run.rc`. To run just the service
fixtures from the repository root, use a new scratch directory.

```rc
rc tests/service/calls.rc `{pwd} /tmp/nervous-calls-$pid
```

The focused checks also passed with forced inline and offloaded GC.
A further 64 runs of the saved failure cases at two and four schedulers
all returned 41.

The focused driver runs the example and the failure cases from source
and saved bytecode on one, two and four schedulers. Expect 42 and 41
respectively. The full suite also exercises existing node and 9P clients.

The timeout test holds back a server reply until the caller has observed
the timeout and verified the reply PID is dead. It then releases two
late sends and reads the updated state. The test checks that unrelated
messages kept their order and that no private notice remains. Other
checks cover reverse-order replies, startup failure, explicit exit,
fault, stale PID, normal return without a reply and immediate shutdown.

## One-for-one supervision

The [supervisor module](../docs/supervision.md) owns the child
monitors, startup deadlines and a shared rolling restart budget.
The [two meters](../examples/supervised_meter.nv) exercise sibling
isolation. The existing counter uses the same supervisor for startup,
journal recovery and escalation on logger loss.

```rc
rc tests/service/supervisor.rc `{pwd} /tmp/nervous-supervisor-$pid
```

On limb the full regression suite passed, including the original
counter recovery and TCP disconnect test. Focused source and bytecode
runs passed at one, two and four schedulers with ordinary, forced
inline and forced offloaded GC. Another 24 saved runs per fixture
at two and four schedulers returned 41 for the failure cases and 42
for the meters. The tests verify exact retry counts, shared credit
consumption, individual renewal, late readiness after a timeout,
shutdown during startup and owner loss.

## Authenticated named-node RPC

[Call a service by name](../docs/actor-services.md#named-node-calls) using
`node.call(session, name, request, timeout)`. A fresh channel number on
one stream identifies the call. The reply actor watches the caller, the
proxy watches the reply actor during lookup and delivery, and the session
reclaims the route when the proxy exits. The existing eight-channel limit
bounds admitted calls alongside watches and ordinary proxies. No local
reference crosses the wire. Reconnecting starts a new session with no
pending requests carried forward.

Run the local pipe fixture or follow the [M33 receiver build and LAN
setup](33-authenticated-streams.md#reproduce) for the two-host check.
Supply a local path to the cross-built receiver on limb.

```rc
rc tests/io/node-stream.rc `{pwd} /tmp/nervous-stream-$pid
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept
```

The local fixture withholds lookup confirmation, checks the channel
close, injects stale frames and fills all eight slots. The TCP pair test
requires `'stream_required` on a direct session. The [shared client
and server](../tests/io/node-stream.nv) exercise missing and failed
services, unsupported messages, concurrent calls and a timed-out request.
Only a subsequent call releases two late sends. The caller checks
mailbox contents and reads the original counter again.

For the LAN cut, zombie must acknowledge on a second channel that it
holds the first request. Only then does limb hang up TCP. The blocked
call has an infinite timeout so only a disconnect can satisfy the test.
Both the blocked call and a subsequent call on the dead session must
return `'noconnection`. The same client VM then opens a newly authenticated
session, updates the fresh counter to 42 by RPC and reads it back through
an ordinary proxy. These two counters start fresh. The durable service below uses the
same reconnect to exercise recovery of state.

### Results

The full limb suite passed. The focused stream test also passed under
forced inline and offloaded GC and in five additional ordinary runs.
It runs from source and saved bytecode, including a four-scheduler
bytecode exchange. The SSH receiver passed `go test ./...` and
`go vet ./...`. The LAN package includes private compiler headers so
zombie can build the backend with 6c.

The limb-to-zombie SSH regression passed both the one-shot and persistent
listener cuts. Both runs returned `'noconnection` and then read 42 and
109 on the replacement session. Client and host key rollover and
retired-key rejection passed. The listener retained its PID and endpoint.
The worker checks found no leftover backend, receiver or Broken workers.

## Durable counter recovery

The [distributed example](../examples/durable_counter.nv) and its
[launcher](../examples/durable_counter.rc) use the M41 supervisor,
local RPC, server loop and named-node RPC. [Usage and guarantees](../docs/actor-services.md#a-durable-distributed-counter).
The 9P counter and this service use the same state transitions, journal
recovery and operation ID rules. The wire protocol and server journal format
are unchanged.

Use the two commands above for the local and LAN regressions. The
one-shot SSH cut and reconnect exercise the durable service. The
persistent-listener trial keeps its independent pending-call test.

1. Limb issues `add 1` with ID `17:1`. A test relay on zombie withholds
   the writer's successful reply. It closes the writer locally, waits
   for the supervisor to report a distinct generation-one PID and reads
   back value 1, version 1. Only then does it acknowledge a separate
   synchronization call. Neither the close request nor the relay is
   exposed by the standalone server.
2. Limb hangs up the TCP connection. The pending write must report
   `'noconnection`. After the receiver and backend exit, the harness
   saves the single 25-byte journal record on zombie.
3. A new zombie VM opens that state directory. Limb's original client
   VM reconnects, reads 1, retries the identical operation and receives
   `'ok`. Reusing the ID for `add 2` must return a conflict.
4. The client checks value 1 and version 1 again. After the second
   backend exits, zombie compares the entire journal with the saved
   record. The local pipe check also exercises the standalone launchers.

The full limb suite passed, including the existing 9P restart,
checkpoint and receipt retirement checks. The stream fixture also
passed with forced inline and offloaded GC. The authenticated
limb-to-zombie run reported `'noconnection`, recovered value 1,
version 1 and an unchanged 25-byte journal after retry and conflict.
The receiver and backend worker audits passed.

## Restarting both VMs

The same LAN command now runs an independent trial in fresh state
directories before key rollover. The original same-client reconnect
test still uses `17:1`. In this trial the [client](../lib/counterclient.nv)
on limb starts with client number 73 and submits `add 1`.

1. Zombie confirms the write through the separate synchronization
   channel. While the RPC is still pending, limb snapshots its 50-byte
   outbox (initialization and intent) and hangs up TCP.
2. Wait for the first client command to exit after `'noconnection`.
   Audit zombie for receiver and backend shutdown. The outbox must be
   unchanged and an offline check must report `${'pending, 73, 1, 1}`.
3. Start a new receiver, backend and client. The client gets no ID or
   amount as an argument. It loads the pending request from disk, checks
   that another add is blocked and calls `'resume`. A second resume has
   nothing pending. The server reports value 1 and version 1 before and
   after retry. Reusing the ID with a different amount still conflicts.
4. Compare zombie's journal with the original 25-byte record. A new
   offline client must report `${'ready, 73, 1, 'ok}`.

The local stream fixture also checks a partial result, a partial next
intent, rejection of a corrupt record and advancement to sequence 2.
[Run the example and inspect the outbox](../docs/actor-services.md#a-durable-distributed-counter).

The full limb suite passed. The stream fixture also passed with forced
inline and offloaded GC. The authenticated limb-to-zombie trial
recovered `73:1` from the pending outbox, recorded success and kept
value 1, version 1 and the same single server record. The remote worker
audits found zero receiver, backend and Broken processes after each
session. The client exits after observing connection loss. The test
covers process restart with retained files. Power loss remains untested.

## Receipt retirement

The [LAN regression](../tests/io/hybrid-peer/lan.rc) continues the
two-VM recovery trial with two fresh pairs of client and server VMs.
Each pair exits and the worker audit runs before the next pair starts.

1. Attempting to compact while `73:1` is pending must fail. After the
   successful retry, verify that zombie refuses both retirement through
   an unseen sequence and a second add before the first is retired.
2. Limb issues `compact`. Zombie stores one retired prefix in a sealed
   51-byte checkpoint. Limb replaces the 75-byte outbox with a 25-byte
   checkpoint retaining sequence 1 and its successful result.
3. Restart both VMs. Send the exact original `add 1` for `73:1` directly
   through `node.call`, bypassing the client outbox. Require
   `"operation ID retired"` before repeating the retirement. Verify
   value 1 and version 1. Compare both files byte for byte with their
   saved checkpoints.

The [pipe fixture](../tests/io/node-stream.rc) also restores the
acknowledged outbox to simulate a lost retirement reply, tries an
incomplete staging file and interrupts checkpoint installation. The
repeated retirement must recover the same files. After 2 and 34 adds,
the one-client outbox and journal measured 75 and 76 bytes respectively.
Explicit compaction reduced them to 25 and 51. A separate client's
live receipt survived retirement of an overflow result. Both forced
GC modes passed. A manual upgrade check resumed a torn third result
from the preceding append-only client and compacted both files.

The bound is per client number. See [retirement and recovery](../docs/actor-services.md#retiring-acknowledged-operations)
for the space and RPC costs.

The full limb suite passed. The authenticated run between limb and
zombie rejected retired operation `73:1` after both VMs restarted.
Value and version remained 1. The 25-byte client checkpoint and
51-byte server checkpoint were byte-identical before and after the
retry. Both worker audits reported no remaining receiver, backend or
Broken processes.

## Batched retirement

[Client and service APIs](../docs/actor-services.md#batching-retirements)
opt into windows of 1 through 32. A writer can have only one uncertain
operation. Earlier operations in the same window have durable results
and remain individually replayable until retirement.

The normal LAN regression continues from the checkpoint for client 73.
With a window of eight, it checks refusal of a gap and of sequence 10
before retirement. The client retires 2 through 9, settles 10 and 11
and submits 12. Zombie withholds the committed reply. Limb hangs up
TCP with a 150-byte outbox and both Nervous VMs exit.

Fresh VMs must read value and version 12 before resuming. Check that
compaction cannot discard the intent, resume 12 from disk, reject 9 as
retired, replay 10 and reject a changed amount for 12. Value and version
must still be 12. The client appends only the result (175 bytes total).
The server compares all 126 bytes of its checkpoint and three receipts
before and after retry. The local pipe test also drains this partial
window and checks the compacted file lengths.

The [timed LAN driver and raw samples](../bench/runs/m41-retirement/README.md)
compare five retirement intervals separately from the fault tests.
The full suite on limb and the authenticated mid-batch restart between
limb and zombie passed. Both the cut and retry ended with zero receiver,
backend and Broken processes.

## Long-lived client

[One actor owns an initialized outbox](../docs/actor-services.md#keeping-the-outbox-open)
under the caller's exclusive directory lock. It reuses the replay
transition for each new durable record. The caller supplies a session
for each request, so the actor's lifetime can span several connections.
The one-shot launcher and the old file format still work.

The eight-write restart check now uses the actor. At the end of the
first window, a failed retirement must leave sequence 10 unassigned.
Two local callers then race through retirement and receive distinct
sequences. After the service commits 12, the test cuts the reply and
checks that the live actor and disk both report a pending write.
A fresh actor after restart must reconstruct the same intent before
connecting. It resumes once, checks that a second resume is a no-op
and compares its state to a fresh replay. The server checks for
retired, live and conflicting retries are unchanged.

The local test also watches an actor exit after owner loss, checks
overflow across a checkpoint and rejects a corrupt outbox at startup.
For the [paired benchmark](../bench/runs/m41-outbox/README.md), pass
`-actor` to the LAN driver. Omit it for fault injection.

## Independent writes

[Named outboxes](../docs/actor-services.md#pipelining-independent-writes)
let independent clients use one stream without sharing a sequence or
an open file. File names include the stable numeric client ID. Keep
one actor per outbox under the launcher lock and share that actor
between callers who need ordering.

The full suite passed on limb. The pipe and authenticated LAN checks
sent adds of 1, 2, 3 and 4 from four clients. The test relay waited
until it had all four requests, forwarded only 1 and 2 and verified
value 3 at version 2. The LAN driver captured all four 50-byte
outboxes with one pending intent each before hanging up TCP. The
files were unchanged after disconnect. Both Nervous VMs exited.

The restarted writer on zombie recovered two receipts from 50 bytes.
Fresh actors on limb resumed their own intents. Value rose to 10 at
version 4 and stayed there through deliberate duplicates of all four
adds. Zombie had four 25-byte records. Each outbox contained its
initialization, intent and outcome. Both worker audits were clean.
The pipe test also rejected a swapped outbox.

The [pipeline benchmark](../bench/runs/m41-pipeline/README.md) uses
`-pipeline` on the same LAN driver. The fault test remains part of
the ordinary run with no extra flag.

## Persistent RPC channels

[Opt-in channel API](../docs/actor-services.md#persistent-rpc-channels)
uses the same authenticated session, service exports, eight-slot table
and application codec. The caller opens a route for one service and
passes the resulting handle to `node.call`. The original session form
continues to open a route per call. Both peers need the extension.

The new `rpc` open uses the existing session's fresh route numbers,
direction parity and service lookup. Each data payload on that route
begins with a 64-bit invocation number. The rest is one encoded term,
up to 4,000 bytes. A matching response permits the next call. An empty
body cancels that invocation's reply address. Cancellation and the
following request come from one actor in order. A response that
crossed cancellation has an old number and is discarded. A separate
local reply PID per invocation shields subsequent calls from service
duplicates. No local PID or reference goes on the wire.

The full limb suite and two-host regression passed. The stream tests
include a stalled open, an owner exiting, overlap on a busy handle,
a timeout followed by a late and duplicate reply, service death and
a simulated wire delivering stale frames during later requests. A
plain TCP session rejects the channel API. The four-write fault test
now uses persistent channels across a real cut. All old handles
reported loss of connection. Both Nervous VMs restarted and the
new channels recovered the original IDs. The final read returned
value 10 and version 4 even after duplicate submissions.

Run the [paired comparison](../bench/runs/m41-channels/README.md) with
`-channels`. The original `-pipeline` runs the fresh route control alone.

## Grouped retirement

The [outbox owner](../docs/actor-services.md#grouped-retirement) can
retire up to eight acknowledged prefixes in one call. The supervised
writer prepares an immutable receipt map and seals it once. Individual
retirement shares the validation and commit path. The journal format
and ordinary single-client API are unchanged.

The full limb suite and the group restart trial over pinned SSH passed.
The fixture counts journal replacements through an owner-bound file
proxy. Malformed input, a duplicate client and a missing second
receipt left the first receipt replayable and caused no replacement.
The client refused a pending add. The valid group committed once.
The relay withheld that response and signaled the separate barrier.
Limb cut TCP with eight 75-byte acknowledged logs still intact.

After both Nervous VMs restarted, every old add was rejected before
the retirement retry. Repeating the group caused zero replacements.
The same 114-byte journal yielded value 36 and version 8. Each outbox
shrank to 25 bytes. The local test also restored one old log alongside
seven compacted logs and repeated recovery. No OS reboot or power
failure is simulated.

Run the standard LAN regression for recovery and pass `-groups` for
the [paired throughput comparison](../bench/runs/m41-group/README.md).
