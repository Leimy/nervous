# M27 · Distributed process monitors

A caller can watch one published actor across a shared node session. The server resolves the service once and installs a native PID monitor before acknowledging success. A missing service or a PID already dead at installation yields `${'error,'noproc}`. An exit after installation can already be in the caller's mailbox when lookup returns.

```
${'ok,watch,ref}=node.lookup_monitor(session,"counter");
${'ok,channel,_}=node.open_monitored(watch,self);
channel ! "stop";
receive {
    ${'down,ref,watch,'exit,${'remote_down,'exit,${'value,"finished"}}} => 'finished;
    ${'down,ref,watch,'exit,'noconnection} => 'unknown
}
```

The local watch PID identifies the remote registration. Each channel opened from it uses the original remote PID. A later publication under the same name needs a fresh lookup. A channel has its own monitor reference. Closing a channel leaves the actor watch usable.

## Outcomes and lifetime

The creator receives one native down notification for the watch PID and reference. A confirmed remote death carries `${'remote_down,kind,detail}`. Kinds are `'normal`, `'exit`, `'fault` and `'exit_limited`. Integers, binaries up to 3000 bytes, and the atoms `ok`, `error`, `none`, `true` and `false` are reported as `${'value,x}`. Other details are reported as `'unavailable`; the remote outcome kind is preserved. Losing contact before observing a terminal report gives `'noconnection`. This leaves the remote outcome unknown.

The creator may call `node.unwatch(watch)`. Cancellation races terminal delivery and yields `'cancelled` if processed first. Owner exit releases the watch. Native `demonitor(ref)` suppresses local notification only. An unexpected observer failure can yield `'watch_failed`. A watch and each open channel consume one slot apiece in the eight-entry session table.

Named-node peers must both use the N27 handshake. Recompile saved programs that embed the earlier node library. The mapper protocol and worker pool protocol are unchanged.

## Regression

From the built project root, run `rc tests/io/node-pair.rc /tmp/nervous-m27-local` with a fresh directory. Append the peer's numeric address to build and run the server on a second 9front CPU host. The aggregate suite already invokes this fixture. It checks missing names, cancellation, channel failure with a surviving watch, explicit death immediately after lookup, the exact reference and exit detail, unrelated traffic, replacement under the old name, and loss of the shared TCP connection. The client checks for duplicate terminal notifications after both live watches observe disconnect.

The full normal aggregate passed on limb (arm64). The monitor fixture also passed locally with inline and offloaded GC stress and with the server built on zombie (amd64). Before the change, all 18 supervised TCP cases passed with offloaded GC stress. The older outstanding-collector report remains unexplained. [Aggregate log](../bench/runs/m27-process-monitors/aggregate-normal.log) · [LAN client log](../bench/runs/m27-process-monitors/lan-client.log) · [Peer build](../bench/runs/m27-process-monitors/peer-build.log)
