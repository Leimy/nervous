# Serving files over 9P

Import `ninep` and call `ninep.serve(peer, name, access, handler)` on a duplex device such as the PID passed by `-U 0`. The call handles one 9P2000 connection until EOF and returns `'ok` on clean shutdown. The module owns framing, negotiation, the fid table, directory entries, offsets and clunks. It serves the default tree without authentication, serializes requests, and negotiates a maximum message size of 2048 bytes. The root is a flat directory. Each name is a single path component up to 128 bytes.

For a constant file, pass `'readonly` and its bytes:

```nv
ninep.serve(peer, "hello", 'readonly, "Hello from Nervous on 9front!\n")
```

To serve multiple files, pass a chain of `${name, access, handler, rest}` tuples ending in `'end` to `ninep.serve_files(peer, files)`. Each name must be unique. Invalid entries return `${'error, 'bad_file}` before the session reads the peer.

```nv
ctl = ${"ctl", 'writeonly, actor, 'end};
ninep.serve_files(peer, ${"value", 'readonly, actor, ctl})
```

Choose `'readonly` (0444), `'writeonly` (0222), or `'control` (0666 for reading and writing). Read-only entries accept constant bytes or an actor PID. Writable entries require an actor. Each file has its own stable qid path for the session, including files served by the same actor. Directory opens capture stat records in declaration order. Reads pack complete records up to the requested count and resume at a record boundary.

When using `serve_files`, an actor receives `${'ninep, from, ref, ${name, operation}}`. For example, a write to `ctl` carries `${"ctl", ${'write, offset, data}}`. Write-only actors still implement `'snapshot` to supply the version and bytes used to compute the reported length; the counter returns an empty binary for `ctl`. The single-file `serve` API keeps its original message shape, `${'ninep, from, ref, operation}`. In both APIs the actor replies to `from` with `${ref, result}`.

| Operation | Handler behavior |
|---|---|
| `'snapshot` | Return `${'ok, version, bytes}` for the current file. The module uses this for walk, open, stat and directory metadata. |
| `${'write, offset, data}` | Apply one complete write and return `${'ok, new_version, new_bytes}` after committing. Return `${'error, reason}` to reject it. |

Versions are unsigned 32-bit integers and the snapshot can contain up to 4094 bytes. An error reason is a binary up to 128 bytes and becomes the client's 9P error string. The handler owns its lifetime. The counter example monitors its serving actor and exits with it.

Each open captures a snapshot for offset reads. On a read/write fid, a successful write also refreshes that fid's snapshot. The module acknowledges the full write count after the handler replies. Control files accept rc's open-with-truncation convention; opening the synthetic file alone sends no mutation to the handler. The handler defines the command and offset semantics. The module rejects creation, removal, stat changes and writes to a read-only fid.

## Independent TCP sessions

Call `ninep.serve_tcp(files, address, entries, output)` to serve the same file definitions on multiple 9P2000 connections. Pass the file service, a numeric 9front `host!port` binary, the same entries accepted by `serve_files`, and an output device for the bound address. Port zero selects an ephemeral port. The call validates the tree before announcing and runs until the service ends. The original duplex-fd entry remains available for `srv -e`.

A dedicated listener uses `spawn_monitor` for each admitted session. For an admitted session it holds the incoming control file until the child opens its own TCP data handle or exits. Each child starts with fresh version negotiation and an empty fid table. EOF, a truncated frame, or a session fault retires that child and releases its socket and slot. Reconnecting creates a new session. All sessions refer to the handler PIDs supplied in the tree, so a counter update is serialized by one shared counter actor.

The listener serves four sessions and reserves one waiting place in TCP accept order. With all four slots occupied, the first additional connection can wait up to three seconds. The listener continues accepting and closes further connections before version negotiation. Their mounts see EOF or a hung-up channel. These refusals leave the fifth caller’s deadline intact. If a slot opens, the listener hands it to that caller. Existing idle mounts retain their fids. A timeout or refusal requires a fresh dial. A client can observe an unmount locally before the server observes the disconnect.

The three-second wait begins when the server handles the offer. TCP backlog time and network or scheduler delays still matter to a caller with an end-to-end deadline.

To bound a caller’s wait, start the client alarm before dialing. In rc, set `address` to the printed `host!port` and `mnt` to an existing directory.

```rc
alarm 1.5 aux/dial tcp!^$address /bin/mount -n /fd/0 $mnt
```

The duration is in seconds. `aux/dial` passes the connected socket on fd 0 to `mount`. One alarm covers the dial, backlog wait, version negotiation and attach. A timeout returns nonempty status. A successful mount stays in the caller’s namespace until unmounted. Each retry is a new dial with its own budget.

Each TCP session has a two-second whole-frame deadline. The clock starts as the session begins reading its first version request. After negotiation the session waits indefinitely for the first byte of a new request. Reading that byte starts one deadline covering the rest of the length header and the payload. More bytes do not extend it. On expiry the session closes the socket and joins its reader. The listener can then admit a waiting client. Only complete frames reach the file actor. Handler execution and reply writes run outside this deadline. Requests on an individual connection remain sequential, and operations waiting for the same file actor still depend on that actor replying. The direct TCP example has no authentication and is intended for trusted clients.

Call `ninep.serve_tcp(files, address, entries, output, duration)` to set a positive deadline in nanoseconds (up to 10¹⁸). The inherited-peer entry points `serve` and `serve_files` keep their original blocking reads.

The regression splits A's `Twrite` in half on an established session. B mounts on a separate connection, reads and updates the same counter, then sees A's completed update. It keeps B mounted while A sends a malformed frame and six further clients connect and disconnect. A second case occupies all four slots, advances four partial writes across the header boundary, and mounts a fifth client while the original sockets are still held open. It checks that all four sockets expire, the counter advances from 0 to 1, and the fifth mount can read again after sitting idle longer than the deadline. A third case keeps four kernel mounts idle, times the refusal of a fifth, checks all four still see an update, then releases one slot and retries the mount successfully. The simultaneous-client regression checks for two prompt refusals and one local alarm, then makes a bounded retry after a slot opens. A separate case dials the fifth first and uses ordinary kernel mounts for the sixth and seventh. Both must fail during negotiation within a second, while all four mounts remain usable. Unmounting one must admit the original fifth connection within a second, and its update must be visible on the three surviving mounts. [Session regressions](../tests/io/ninep-sessions.rc)

[Read-only example](../examples/hello9p.nv) · [Counter and rc instructions](../examples/README.md#mount-an-actor-backed-counter) · [Module source](../lib/ninep.nv)

## Service process lifetime

`examples/counter9p.rc` runs the server with `nervous -J` in both duplex
and TCP mode. An interrupt goes to the VM's ordinary shutdown path. Hard
death of the launcher or VM causes an independent watcher to terminate
the service's remaining host processes. The counter keeps its exclusive
state lock. Start another instance with the same state directory after
the old generation exits. A client with a pending write can then remount
and resume the same operation ID. When operating the counter through the
9front lock utility, use the private launch note group to stop the whole
service. Killing only that utility does not signal its children.

The guard supervises one local service generation. Run the TCP counter under
[nvrestart](../man/1/nvrestart) with an explicit address to restart it locally
on failure. Each launch gets a fresh copy of the address on stdin. Readiness
comes from the bound address on stdout. The application journal and client
outbox handle replay across generations. [Automatic restart regression](../milestones/34-local-service-restart.md).
The [two-node recovery regression](../bench/counter-recovery/README.md#guarded-service-ownership)
exercises these together against a live sibling service.
