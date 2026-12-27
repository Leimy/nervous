# One-for-one supervision

The [supervisor module](../lib/supervisor.nv) helps one local actor
start and monitor a group of named children. A failed child gets a new
PID and a new generation. Healthy siblings keep their PIDs and state.
The application decides how each child recovers its own state.

Run the [two meters](../examples/supervised_meter.nv) from the project root.

```rc
./nervous -L lib -r examples/supervised_meter.nv main
```

The left meter holds 42 and the right holds 7. The program stops the
right meter with an explicit exit, waits for its replacement, checks
that it starts at zero and reads 42 from the original left meter.

## Starting a group

Spawn a dedicated supervisor actor with `spawn_monitor`. Inside that actor,
create the initial state and pass it to a tail-recursive loop.

```nv
fn pair(owner) {
    drive(owner, supervisor.new(owner, ['left, 'right], 2, 10000000000))
}
```

Names are unique atoms or binaries. Children initialize in list order,
one at a time. The third argument is the maximum number of replacement
starts across the group during the period in nanoseconds. The optional
fifth argument is the time allowed for each child to become ready.
Omitting it means `'infinity`. Finite durations are positive integers
up to 10^18 ns. Bad settings, malformed lists and duplicate names
exit the supervising actor before the first start.

Call `supervisor.next(state)` to get an event. Pass only the updated
state to the next iteration. Nervous resolves function names statically,
so the application supplies the actual spawn in the start arm.

```nv
fn drive(owner, state) {
    match supervisor.next(state) {
        ${'start, _, _, ticket} => {
            child = spawn_monitor meter(self);
            drive(owner, supervisor.started(ticket, child))
        };
        ${'ready, name, gen, pid, s} => {
            owner ! ${name, gen, pid};
            drive(owner, s)
        };
        ${'down, _, _, _, _, _, s} => drive(owner, s);
        ${'renewed, s} => drive(owner, s);
        ${'info, _, s} => drive(owner, s);
        'stopped => 'ok
    }
}
```

| Event | What the application does |
|---|---|
| `${'start, name, gen, ticket}` | Choose the function by name, then pass its `spawn_monitor` pair to `supervisor.started` exactly once in the same actor. |
| `${'ready, name, gen, pid, s}` | Publish the new PID. `supervisor.child(s, name)` returns the last ready PID or `'none` for a missing, starting or retiring child. |
| `${'down, name, gen, phase, kind, detail, s}` | Inspect the failure. Calling `next(s)` continues with a replacement queued. Calling `supervisor.stop(s)` instead drains the group. |
| `${'renewed, s}` | One restart credit returned. |
| `${'info, message, s}` | Handle an application message or unrelated monitor notification. |
| `'stopped` | The owner died or the supervisor received `'shutdown`. All tracked children and alarms have exited. Return from the loop. |

A child should monitor its supervisor at entry, signal
`server.ready(parent)` once initialization succeeds, and handle
`${'stop, parent}` and the supervisor's down notice even during
initialization. Do not use `server.await_ready` on this watch. The
supervisor must receive both the readiness and down messages itself.

## Failures and budgets

A return, explicit exit or fault before readiness reports `'starting`.
After readiness the phase is `'running`. The library preserves the
[monitor outcome](semantics.md#local-process-monitors) in both cases.
Continuing after a normal return also restarts the child. The
[journaled counter](../examples/supervised_counter.nv) instead stops
on normal counter completion or loss of its required logger.

Initial generation zero is free for each name. Every subsequent start
spends one credit, including a retry that fails during initialization.
Each credit has its own monitored timer actor. The credit returns when
the timer's down notice reaches the supervisor. If a replacement is due
with no credit left, the supervisor signals and joins the group, then
exits with `'restart_limit`. With a limit of two, a repeatedly failing
first child gets three attempts before exhaustion if no credit expires.
Zero permits no replacements. Keep groups and budgets small enough for
the VM's process, mailbox and monitor limits.

The [bounded worker pool](pool.md#restart-budgets) shares this
[credit and timer code](../lib/restart_budget.nv). On exhaustion it
rejects queued work and lets assigned callbacks drain.

The optional startup timer begins when the alarm actor starts waiting.
If its expiry arrives before readiness, the supervisor requests a stop,
ignores late readiness and waits for the child to exit before reporting
`'starting, 'timeout, 'none`. Timer delivery follows normal scheduler
rules. A timeout cannot force a child to stop. An uncooperative child
can delay restart and shutdown indefinitely.

## Ownership and recovery

Shutdown is terminal. `supervisor.stop(s)` signals all live children
before joining any of them, cancels outstanding alarms and returns
`'stopped`. A supervisor crash instead relies on each child watching
its parent. Monitors do not terminate other actors.

The supervisor owns local restart decisions. A remote client losing
contact must reconnect and look up the service again. An interrupted
write can already have taken effect. See [actor calls](actor-services.md),
[the M28 recovery experiment](../milestones/28-local-supervision.md)
and [the M34 foreground restart policy](../bench/counter-recovery/README.md#automatic-local-restart).

## Background

**Original M28 proposal.** See [the implementation and guest results](../milestones/28-local-supervision.md). Run a counter and a logger under a local supervisor. Give the counter permission to restart after a fault. Keep the logger running throughout. Use a second node to observe the counter so the example exercises the difference between a child dying and a client losing contact.

### What we can reuse

The driver service already makes a difficult recovery decision. A C driver can write a journal entry and die before replying. The service reports an error for that call and can start another driver for a later request. Its regression checks the journal for duplicate effects. Its lifetime restart budget and on-demand restart are specific choices worth preserving. [Driver service and crash test](../milestones/17-driver-services.md)

Local actors have atomic monitored spawn. Across nodes, a watch identifies one actor throughout its lifetime. A client can observe the old actor's exit and look up its replacement. An isolated client can also receive `noconnection` while the original actor continues serving other clients. Restart authority therefore belongs with the local owner in this experiment. [Local monitored spawn](../milestones/13-atomic-spawn-monitor.md) · [Remote watches](../milestones/27-process-monitors.md)

### What to borrow from OTP

One-for-one supervision gives each child an owner who knows when to start it, when it is ready, and which failures justify another start. A restart limit over a time window lets repeated startup failures reach the owner's caller. Sibling processes can keep their state and continue useful work. [OTP supervisor principles](https://www.erlang.org/doc/system/sup_princ.html)

OTP's generic server also gives clients a named operation and lets one process own the state behind it. Nervous already expresses the application side of that pattern with an ordinary receive loop. The RPC example shows how a fresh reference distinguishes a reply from unrelated mailbox traffic. Keep the counter and logger loops explicit for the experiment. M41 extracts [call handling and service events](actor-services.md) and demonstrates readiness and monitored shutdown in the [meter](../examples/meter.nv). Restart policy still belongs to the local owner. [RPC example](../examples/rpc.nv) · [OTP generic server](https://www.erlang.org/doc/system/gen_server_concepts.html)

### Original acceptance questions

1. Have the local owner install the child monitor at spawn and publish the child only after it signals readiness. Exercise a child that fails during initialization.
2. Crash the ready counter after a journaled update and before its reply. Observe one exit, a fresh counter identity, uninterrupted logger state and exactly one journal entry. The restarted actor needs an explicit recovery policy for its state.
3. Cut the client's connection while the counter is healthy. Check from the server side that the same child is still running. A lost reply leaves the update's outcome unknown to the caller.
4. Exhaust a small restart budget and observe the supervisor's terminal reason. During intentional shutdown, stop and join the children without triggering replacement. Also kill the supervisor unexpectedly and check what becomes of its children. A one-way monitor alone provides no forced child termination.

These cases would tell us which parts belong in a reusable library and whether owner death needs a stronger runtime guarantee. Distributed links, additional restart strategies and a generic callback interface are separate design decisions.
