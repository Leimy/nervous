# Supervision after M27

**Original M28 proposal.** See [the implementation and guest results](../milestones/28-local-supervision.md). Run a counter and a logger under a local supervisor. Give the counter permission to restart after a fault. Keep the logger running throughout. Use a second node to observe the counter so the example exercises the difference between a child dying and a client losing contact.

## What we can reuse

The driver service already makes a difficult recovery decision. A C driver can write a journal entry and die before replying. The service reports an error for that call and can start another driver for a later request. Its regression checks the journal for duplicate effects. Its lifetime restart budget and on-demand restart are specific choices worth preserving. [Driver service and crash test](../milestones/17-driver-services.md)

Local actors have atomic monitored spawn. Across nodes, a watch identifies one actor throughout its lifetime. A client can observe the old actor's exit and look up its replacement. An isolated client can also receive `noconnection` while the original actor continues serving other clients. Restart authority therefore belongs with the local owner in this experiment. [Local monitored spawn](../milestones/13-atomic-spawn-monitor.md) · [Remote watches](../milestones/27-process-monitors.md)

## What to borrow from OTP

One-for-one supervision gives each child an owner who knows when to start it, when it is ready, and which failures justify another start. A restart limit over a time window lets repeated startup failures reach the owner's caller. Sibling processes can keep their state and continue useful work. [OTP supervisor principles](https://www.erlang.org/doc/system/sup_princ.html)

OTP's generic server also gives clients a named operation and lets one process own the state behind it. Nervous already expresses the application side of that pattern with an ordinary receive loop. The RPC example shows how a fresh reference distinguishes a reply from unrelated mailbox traffic. Keep the counter and logger loops explicit for the experiment. Consider extracting call handling once two services need the same rules for deadlines, late replies and actor death. [RPC example](../examples/rpc.nv) · [OTP generic server](https://www.erlang.org/doc/system/gen_server_concepts.html)

## What would justify a library

1. Have the local owner install the child monitor at spawn and publish the child only after it signals readiness. Exercise a child that fails during initialization.
2. Crash the ready counter after a journaled update and before its reply. Observe one exit, a fresh counter identity, uninterrupted logger state and exactly one journal entry. The restarted actor needs an explicit recovery policy for its state.
3. Cut the client's connection while the counter is healthy. Check from the server side that the same child is still running. A lost reply leaves the update's outcome unknown to the caller.
4. Exhaust a small restart budget and observe the supervisor's terminal reason. During intentional shutdown, stop and join the children without triggering replacement. Also kill the supervisor unexpectedly and check what becomes of its children. A one-way monitor alone provides no forced child termination.

These cases would tell us which parts belong in a reusable library and whether owner death needs a stronger runtime guarantee. Distributed links, additional restart strategies and a generic callback interface are separate design decisions.
