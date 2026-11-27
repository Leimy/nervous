# M25 — Shared connections between nodes

A node has a name, a fresh 16-byte incarnation and one TCP listener. Two connected nodes share one full-duplex transport for lookups, messages and monitor notifications in either direction. Each node maintains its own registry of exported actors. M24 direct actor exports remain available. [Implementation](../lib/node.nv) · [Channel protocol](../lib/node_session.nv)

## Using a node

```nervous
h=node.start(files,"jobs@zombie","192.168.1.6!0",output);
'ok=node.publish(h,"counter",target)
```

The output stream receives the numeric bound address. Pass `'none` to suppress that write. On another running node, pass its handle and the published address to `node.connect`. Node handles, sessions, proxies and monitor references live in the VM that created them.

```nervous
${'ok,s,incarnation}=node.connect(h,"jobs@zombie",address);
${'ok,pid,watch}=node.lookup(s,"counter",self);
pid ! ${"add",37};
receive {
    ${'remote,pid,total} => total;
    ${'down,watch,pid,'exit,reason} => exit reason
}
```

A server actor receives `${'remote,reply_pid,value}` and can send its response with `reply_pid ! answer`. A lookup from the other end of the same session works the same way. `node.peer(h,name)` returns the current session and incarnation, or `'none`. `node.connect_pinned(h,name,address,incarnation)` requires an exact match. `node.disconnect(s)` retires the shared session and affects all of its channels.

## Session and actor lifetimes

The handshake checks the requested node name and exchanges incarnations before admitting traffic. For simultaneous pending dials, the node with the lexicographically smaller byte name owns the surviving outbound connection. A sole dial in either direction succeeds. Up to 32 concurrent local callers can share a pending dial. Additional callers receive `busy`. Each node admits up to four connected or pending peers, subject to the VM file service's available handles.

Lookups allocate monotonically increasing channel numbers, odd in one direction and even in the other. Each channel binds a remote actor lifetime to a monitored local proxy. Two lookups of the same actor allocate separate proxies and watches. Native PID values remain local to their VM. When the actor exits, its channels receive the termination kind, and its registration is removed. A replacement can publish the same name. An old proxy stays retired. A proxy that cannot encode a value exits with its codec error. Its counterpart observes `channel_closed`, and the underlying service can continue accepting lookups. Session loss gives live channel proxies `noconnection`; each registered watcher gets one ordinary monitor notification. Applications choose whether to look up a replacement or repeat a request.

A session supports eight live channels total across both directions. A ninth lookup returns `busy`. Each channel admits one outstanding data frame of up to 4,000 encoded payload bytes per direction. The receiver issues credit after the local send to the destination returns. Thus at most 32,000 bytes of unacknowledged application payload per direction can be in the shared transport. Waiting application sends remain in each proxy's bounded VM mailbox. Control frames and mailbox storage are separate from that byte count. A granted credit puts the channel's next frame at the back of the transport FIFO. A credit lets the sender transmit its next frame. The application must send its own acknowledgement when it completes work.

The wire value vocabulary is [M24's bounded codec](24-distributed-messaging.md). Node names and service names are binaries. This implementation assumes trusted peers and provides no transparent replay, authentication or encryption.

## Verification

The two-service test drives 100 ordered logger messages, requires the counter reply before the logger finishes, then terminates and replaces the counter. A reverse lookup succeeds on the same socket. The harness compares the kernel conversation before the flood and after replacement, then hangs it up and checks both live watches. The simultaneous-dial test holds two real TCP relays until both nodes have initiated connections, releases them, observes the losing relay retire and exchanges messages both ways through the surviving relay.

```rc
mk nervous
rc tests/io/node-pair.rc /tmp/nervous-pair-$pid
rc tests/io/node-race.rc /tmp/nervous-race-$pid
rc tests/io/node-pair.rc /tmp/nervous-pair-lan-$pid 192.168.1.6
```

[Guest and LAN evidence](../bench/runs/m25-m26-nodes/results.txt) · [Named discovery](26-node-mapper.md)
