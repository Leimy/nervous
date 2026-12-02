# M24 — Explicit remote messaging

An actor can publish a TCP endpoint for one local actor. A client connects explicitly and receives a local proxy PID for that particular actor export. Send with ordinary `!`. The receiving actor gets a message containing a reply PID and a decoded value. The peer that initiated the connection can also receive unsolicited messages through its designated local recipient.

```nervous
// Server entry, with address, output stream and file service supplied locally.
dist.serve(files,address,output,target)

// Client, after reading the published numeric host!port.
${'ok,peer,watch,id}=dist.connect(files,address,'discover,self);
peer ! ${"add",37};
receive {
    ${'remote,peer,${'ok,total}} => total;
    ${'down,watch,peer,'exit,why} => exit why
}
```

The server reads `${'remote,reply,message}` from its mailbox. It can send `reply ! value`. The complete counter implementation and client are in [the executable regression](../tests/io/distributed.nv).

## Identity and failure

Each call to `serve` obtains 16 random bytes on the exporting host and binds that identity to the supplied target for the lifetime of the listener. The portable address of the export is the pair `${address,id}`. A recipient of that pair can call `dist.connect(files,address,id,self)`. Use `'discover` only when intentionally choosing the current export. A pinned connection to a different export returns `${'error,'stale_pid}` before sending application data. Restarting the listener creates a new identity even if the process or TCP port number is reused.

Each connection has a fresh local proxy and an atomically registered monitor. A second local actor can monitor the same live proxy. A new monitor on an already retired proxy gets the ordinary local `noproc` outcome. Any local holder can call `dist.disconnect(peer)` to request session closure. The original monitor observes `noconnection`. Reading EOF, losing the connection, or exceeding the ten-second handshake or write deadline ends the proxy with `'noconnection`. A received terminal frame carries `${'remote_down,kind}`, with kind `'normal`, `'exit`, `'fault`, `'exit_limited` or `'noproc`. Version 1 carries the kind only. A peer can lose contact before a terminal frame arrives. A quiet network partition becomes observable when TCP detects it or an attempted write expires. Applications decide whether to reconnect and whether an operation is safe to repeat.

## Wire and limits

A server sends the four ASCII bytes `NVD1` and the 16-byte export identity. A client checks the identity and echoes it after `NVA1`. Each subsequent frame begins with a big-endian 16-bit body length (1–4094). Body tag 1 carries one value. Body tag 2 carries one termination-kind byte. A value can be a signed 64-bit integer, a finite binary64 float (value tag 12 followed by eight big-endian bytes on float-capable peers), a binary, tuple of zero to three values, or the atom `'ok`, `'error`, `'true`, `'false` or `'none`. Use binaries for application-specific names. The codec rejects unsupported local values, excess depth (32 levels), trailing data and oversized frames. Protocol tags never intern peer-supplied atoms. [Codec](../lib/dist_wire.nv)

A proxy writes one frame at a time. Waiting sends use the runtime's bounded actor mailbox. A send exceeding its word budget faults the sender with `mailbox_full`. Sending to a retired proxy follows ordinary stale-PID semantics. A successful local send does not acknowledge delivery. Unsupported values terminate the proxy when it encodes them. Each listener admits up to four sessions. Each session owns two native data handles so a blocked read can coexist with a write.

This protocol assumes trusted peers and a trusted network. Export identities distinguish lifetimes. Authentication, encryption, node-wide routing, and transport of native PID or Ref values are outside version 1. Each exported actor has its own listener.

## Regression

From the built project root, run the regression in a fresh guest directory. The optional second argument runs the server on another 9front host via noninteractive `rcpu`; application traffic uses direct TCP.

```rc
mk nervous
rc tests/io/distributed.rc /tmp/nervous-dist-local-$pid
rc tests/io/distributed.rc /tmp/nervous-dist-lan-$pid 192.168.1.6
```

The client increments the remote counter to 37. The harness hangs up the specific TCP conversation while both VMs remain alive. After observing `noconnection`, the client pins the original identity, reconnects and reads 37. It then asks the actor to exit, observes the remote exit, and gets `noproc` when it connects again. The harness restarts the server VM on the same port. The client verifies rejection of its old identity and reads zero from a fresh export. With four sessions established, a fifth completes its handshake after one closes. The aggregate runs the local variant. [Recorded results](../bench/runs/m24-distributed-messaging/results.txt)
