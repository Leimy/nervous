# Bounded local workers

Use [pool](../lib/pool.nv) to serve many callers with a fixed number of
workers and a limited waiting list. Run the [square example](../examples/pool.nv)
from the repository root.

```rc
mk nervous
./nervous -L lib -p 4 -r examples/pool.nv main
```

It prints 144. The four workers are ordinary Nervous actors. The same
example runs on one scheduler. The launcher flag controls schedulers,
independently of the worker count.

```nv
import pool;

fn square(n) { n * n }

fn main() {
    ${'ok, p, w} = pool.start(4, 32, fn square);
    ${'ok, answer} = pool.call(p, 12, 1000000000);
    'ok = pool.stop(p);
    receive { ${'down, w, p, 'normal, _} => answer }
}
```

## Admission

`pool.start(workers, pending, f)` returns `${'ok, pid, watch}` or an error.
Supply a positive worker count, a nonnegative queue limit and a local
unary function. Zero pending means reject immediately when all workers
are occupied. The owner should consume the pool monitor on exit.

`pool.call(pid, input, timeout)` makes one synchronous request. The timeout
is a duration in nanoseconds or `'infinity`. Zero returns a timeout without
submitting. A fresh reply actor holds the input. It sends only a PID and
reference to the manager, and hands the input to a worker on demand.
A single timed receive covers waiting for a slot and waiting for an answer.
The caller joins the reply actor before returning, including on timeout.

| Outcome | Meaning |
|---|---|
| `${'ok, value}` | The callback returned this value. An application error value also arrives inside this envelope. |
| `${'error, 'busy}` | All slots and queue entries were taken. No worker received the job. Back off before retrying. |
| `${'error, 'restart_limit}` | The pool exhausted its [restart budget](#restart-budgets) before assigning the job. |
| `${'error, 'closed}` | The service closed before handing off the request. |
| `${'error, 'timeout}` | The caller stopped waiting. If the job was handed off, its outcome can be unknown. |
| `${'error, ${'worker, kind, detail}}` | A worker died during the job. A replacement can take the next ticket if the budget permits. The pool never replays a failed job. |
| `${'error, ${'down, kind, detail}}` | The pool exited. |
| `${'error, ${'waiter, kind, detail}}` | The private reply actor failed. |

Jobs are dispatched in FIFO order within each group. The manager
[rotates between groups](#scheduling-submitted-jobs) and monitors queued
reply actors and removes dead tickets. A worker also monitors the address
before requesting input, covering a timeout racing with dequeue. Once
the offer has exited, a queued ticket cannot deliver its input. A callback
that already got its input can run to completion. Its slot stays occupied,
and a late answer cannot pollute the caller's mailbox. A timeout cannot
undo side effects. Use [operation IDs](actor-services.md#a-durable-distributed-counter)
if retries need to survive an uncertain outcome.

## Worker deadlines

Use the fourth argument to limit how long each callback can run. This
example gives each worker 1.5 seconds and the caller five seconds.

```nv
${'ok, p, w} = pool.start(4, 32, fn square, 1500000000);
result = pool.call(p, 12, 5000000000)
```

The three-argument form leaves callback execution unlimited. The four-argument
form requires a positive integer duration in nanoseconds. Rebuild
Nervous and recompile saved pool programs to use the new instructions.

The [execution deadline](semantics.md#execution-deadlines) starts just
before the worker invokes the callback, after reservation, queueing and
input handoff. It includes time inside `receive` and computation. The
worker clears its private token before sending a successful answer.
Expiry faults the worker. The manager keeps the slot charged until it
observes the exit. If the [restart budget](#restart-budgets) allows,
a replacement can then take the next job.
The failure counter includes expired callbacks. The failed job is never
replayed and its ticket stays spent.

| Result | Meaning |
|---|---|
| `${'error, 'timeout}` | The caller stopped waiting. The worker may still be running. |
| `${'error, ${'worker, 'fault, 'deadline_exceeded}}` | The local pool observed the worker deadline fault. |
| `${'error, 'deadline_exceeded}` | The remote gateway reported that same fault. |

A deadline cannot undo side effects, terminate actors spawned by the
callback or interrupt a blocking host call. Execution checks happen at
dispatch and when clearing the token. Use operation IDs to recover an
uncertain write, even after a confirmed deadline fault.

[Two-peer regression](../milestones/44-bounded-services.md#stuck-workers)

## Restart budgets

Pass two more arguments to limit replacement starts across the whole
pool. This pool gives each callback 15 seconds and allows two replacements
in a rolling 60-second window.

```nv
${'ok, p, w} = pool.start(4, 32, fn square, 15000000000, 2, 60000000000);
${'ok, 2} = pool.restarts_left(p)
```

The six arguments are worker count, pending limit, callback, execution
time limit, maximum replacements and window duration. Both
durations are positive integer nanoseconds. The six-argument form also
accepts `'infinity` for execution. The maximum is a nonnegative integer.
Zero means the first worker death closes the pool. The three- and
four-argument forms retain unlimited replacements and report
`${'ok, 'infinity}` from `pool.restarts_left(p)`.

Initial workers are free. Each replacement, including one after a worker
deadline, spends a credit. As in the [supervisor](supervision.md#failures-and-budgets),
each spent credit has a monitored timer. The manager restores that credit
when it processes the timer's normal exit. Keep the budget small relative
to the process limit. With zero credits, healthy workers still take jobs.
A death requiring another replacement before a credit returns triggers
terminal shutdown.

| Work at shutdown | Outcome |
|---|---|
| The job that killed the worker | Its caller gets the usual worker error. The pool never replays it. |
| Queued jobs and waiting reservations | Callers receive `${'error, 'restart_limit}`. Queued inputs never reach a worker. Unused tickets are invalidated. |
| Already assigned jobs | Workers finish or fault under their original deadlines. Callers can still receive their results. |
| Pool owner | After joining workers and timers the manager exits. The owner receives `${'down, w, p, 'exit, 'restart_limit}`. |

The [remote gateway](#distributed-admission) keeps its routes alive so
replies can drain. It rejects further reservations with `'restart_limit`.
Once clients have finished, send `gateway ! 'shutdown` and join its
monitor. Owner exit also retires the gateway. Recovery requires a new
pool. Reopening a connection alone cannot restore the budget.

With only a shared budget, one peer can exhaust it for everyone.
[Per-client isolation](#per-client-failure-isolation) can cut that peer
off sooner. An explicit queue rejection confirms that a job never ran.
A timeout, lost connection or worker fault may leave effects behind.

[Two-client LAN check](../milestones/44-bounded-services.md#restart-budgets)

## Per-client failure isolation

Supply a seventh argument to quarantine a remote client after a chosen
number of worker failures. This example gives each callback 15 seconds,
allows five replacement starts across the pool per rolling minute, and
quarantines a client on its third failure in that minute.

```nv
${'ok, p, w} = pool.start(4, 32, fn square, 15000000000, 5, 60000000000, 3);
${'ok, gateway, watch} = pool_remote.start(p, 120000000000, "jobs@zombie")
```

Choose a positive integer threshold no greater than the pool maximum.
Omitting it keeps the existing shared budget alone. The pool uses the
same [peer label](#sharing-reservations-between-peers) as the fair queue.
Bind every gateway for the same authenticated client to the same label,
including aliases and reconnects. Without a label the gateway has its
own private group, so replacing it starts a new identity.

Every replacement still costs one pool credit. While the credit is
outstanding it also counts against the client whose assigned job lost
the worker. This includes execution deadline faults. Local calls and
idle worker deaths charge only the pool. Caller timeouts and ordinary
error return values do not themselves spend credits. Each credit's timer
removes its own charge, so quarantine lifts automatically when the count
drops below the threshold. The last renewal clears the peer’s failure history.

When a client reaches the threshold, the manager removes that client's
queued jobs and waiting reservation requests before assigning the next
job. It revokes unused tickets and leaves assigned work to finish under
its original deadline. Other clients keep their places in the queue.

| Request | Result during quarantine |
|---|---|
| Faulting job | The usual worker error or deadline fault. No replay. |
| Queued job, waiting reservation, new `reserve` or `reserve_wait` | `${'error, 'quarantined}`. No callback starts for the rejected request. |
| Attempt to reuse a revoked ticket | `${'error, 'stale}`. Discard it. |

Quarantine limits new work. Jobs already assigned to the same client can
still fault, and several clients can spend the remaining shared credits.
When another replacement would exceed the pool budget, the pool follows
the [terminal shutdown rule](#restart-budgets) even with isolation on.
Use separate pools if clients must have independent failure limits.

[Two-peer LAN regression](../milestones/44-bounded-services.md#per-client-failure-isolation)

## Monitoring and shutdown

`pool.stats(pid)` returns `${'ok, ${active, pending, peak, busy, failures}}`.
The first two numbers count charged capacity, including unused remote
tickets. The first fills up to the worker count, the second counts the
remainder. Peak is the high-water mark of the second. The last two count
immediate overload rejections and worker deaths since startup. A gateway
wait that expires later does not increment the rejection count.

Use `pool.usage(pid)` to distinguish work from reservations. It returns
`${'ok, ${assigned, queued, held}}`. Only submitted jobs can be assigned
to a worker or queued. A job remains assigned until the manager sees a
result or worker death. With 36 unused tickets on a four-worker pool,
`stats` starts with 4 and 32 while `usage` reports 0, 0 and 36.

`pool.stop(pid)` stops admission, revokes unused tickets, rejects
queued work and waits for all workers to exit. The same drain starts
when the owner exits. An assigned callback can finish or fault during
drain. Its execution deadline remains in force. No replacement starts
during shutdown. An unlimited callback can block shutdown indefinitely.
Avoid stopping the pool from inside a callback.

## Distributed admission

[pool_remote](../lib/pool_remote.nv) lets a connected peer reserve one
place before it sends the input. Local and remote callers compete for the
same capacity. The manager monitors each unused ticket and charges it
against the limit of workers plus pending jobs. A busy reply consumes
no slot. Only a successful submission enters the dispatch queue.

Import `pool_remote` and `node`. Start a gateway next to the pool and include it in the exports of an
[authenticated stream](actor-services.md#named-node-calls). Each unused
reservation in this example has a five-second lease.

```nv
${'ok, p, pw} = pool.start(4, 32, fn square);
${'ok, gateway, gw} = pool_remote.start(p, 5000000000, "jobs@zombie");
${'ok, session} = node.stream(files, input, output, "client@limb",
    "jobs@zombie", [${"pool", gateway}]);
```

Keep the owner alive and observe the two watches. The gateway can serve
several streams for the same peer. Send it `'shutdown` before stopping the pool.
The SSH listener can be on either end. The LAN example dials from limb,
then zombie uses the reverse direction to submit work.

On the peer, open one route on the established session. Send only a
reservation request until the grant arrives. This example assumes a
successful call and a callback that squares integers.

```nv
${'ok, link, watch} = pool_remote.open(session, "pool");
${'ok, id} = pool_remote.reserve(link, 1000000000);
${'ok, 144} = pool_remote.submit(link, id, 12, 1000000000);
pool_remote.close(link);
receive { ${'down, watch, link, 'normal, _} => 'ok }
```

- `reserve` returns `${'ok, id}` or an error such as `${'error, 'busy}`.
  [Quarantine](#per-client-failure-isolation) returns `${'error, 'quarantined}`.
  A route can hold several reservations but handles one command at a
  time. Concurrent commands can get `'in_use`. Unused tickets can be
  submitted in any order.
- `pool_remote.reserve_wait(link, timeout)` tries the same admission
  policy first. If every place is taken and no hold can move, it can
  [wait for the next available place](#scheduling-submitted-jobs).
  It returns the same grant as `reserve`. Use this with a gateway that
  supports waiting. Older gateways reject the new command.
- `submit` consumes a ticket once. The job and the return value must
  fit the existing node wire format and frame limit. A callback fault
  reports `${'error, 'worker}`. Keep side effects idempotent if retrying.
- `pool_remote.cancel(link, id, timeout)` abandons an unused ticket.
  Cancel, expiry and disconnect release capacity through monitor
  notifications. The next admission can race with cleanup.
- The application sees a number. On the server, that number belongs
  only to the local proxy PID that requested it. Foreign, expired,
  displaced, unknown and spent tickets return `${'error, 'stale}`.
  Discard every ID when the link closes. Numbers are local to a running gateway.
- The lease starts on admission and covers the wait for submission.
  The separate client timeout covers a command round trip. A timed-out
  in-flight command can close the link to isolate late replies. Open a
  fresh route after a timeout. Loss after handoff leaves the outcome
  uncertain. A running callback keeps its slot until it finishes or dies.

The gateway monitors the actual proxy on every ticket. Its death retires
the offer, including a ticket queued behind a busy worker. This relies on
disconnect detection. The finite lease also releases unused capacity
if a live peer goes silent. Neither mechanism limits bytes sent by an
uncooperative peer. The transport still has to decode incoming frames.

### Sharing reservations between peers

Choose a nonempty binary label for each authenticated peer in the local
service configuration. Use the same label for its gateways on the same
pool, including reconnects and aliases. Only export a peer's gateway to
that peer. Never take the label from a request. The two-argument
`pool_remote.start(p, lease)` gives each gateway a private group shared
by all its routes. A shared budget never grants access to another
route's ticket.

A lone peer can reserve all 36 places. As long as there is room, a new
reservation takes a free place. At capacity the pool counts running,
queued and held claims for each peer. It takes the newest unused ticket
from the largest eligible holder with at least two more claims than
the requester. Ties between donors go to the newest unused grant.
Thus two peers can settle at 18 each without swapping tickets back and
forth. As soon as one releases its share the other can use it all.

The pool processes redemption and displacement one at a time. If
displacement wins, submitting the old ticket returns `${'error, 'stale}`
and that submission never runs. Request a new reservation before trying
again. A timeout or lost reply is still ambiguous. If redemption wins,
other peers cannot displace the job. A quarantine can still remove a
queued job from the offending peer. When no ticket can move,
`reserve` returns `'busy`. Local `pool.call` also returns `'busy` at capacity.

### Scheduling submitted jobs

When a peer needs a turn at a full pool, use the waiting form before
sending the job. This example assumes a successful call to a square worker.

```nv
${'ok, id} = pool_remote.reserve_wait(link, 2000000000);
${'ok, 144} = pool_remote.submit(link, id, 12, 1000000000)
```

The manager keeps a FIFO of reservation requests. Each peer can have one
request in line across all its routes and gateways. The whole line is
bounded by the worker count plus the queue limit. A duplicate or a full
line returns `'busy`. Waiting carries no job input and takes no work slot.
`pool.waiting(p)` returns `${'ok, count}` for this line. `pool.usage(p)`
continues to count only admitted work and held tickets.

When a place opens, the manager grants it to the head of the line before
processing new arrivals. The gateway limits the wait to one lease interval
and returns `'busy` on expiry. A grant starts a fresh submission lease.
The client timeout still bounds the round trip. A route that closes or
times out loses its place through the ticket monitor. Avoid waiting on a
route whose own unused tickets are needed to make progress.

The [dispatcher](../lib/pool_queue.nv) rotates among peers with queued
jobs. Local calls share one group. Remote jobs use the same locally
assigned group as their reservations. Jobs within a group keep the order
in which the manager accepted them. Completion order can differ when
several workers run at once. Canceling a queued job consumes no turn.

With A alone, all four workers can run A. When B is waiting for a grant,
a free worker takes the next queued A job immediately. Once B submits,
B takes the next turn ahead of A's backlog if A and B are the only
groups and A ran last. This guarantees turns in units of jobs. Slow
callbacks can still delay everyone. Set a [worker deadline](#worker-deadlines)
to limit a stuck callback.
See the [36-job LAN check](../milestones/44-bounded-services.md#submitted-work).

[Two-host acceptance and reproduction](../milestones/44-bounded-services.md#distributed-admission)

## Scope

The bound applies to work admitted into the pool. Each outstanding call
also needs a caller and a reply address. A flood can still exhaust VM
process, mailbox or heap limits before admission. Bound the number of
clients and the size of inputs. Use trusted callbacks that respect their
worker's mailbox. The queue is volatile and local to one VM. The existing
[TCP prime pool](../lib/worker_pool.nv) has its own protocol.

[Tests](../tests/service/pool.nv) · [Workload and measurements](../bench/runs/m44-pool/README.md)
