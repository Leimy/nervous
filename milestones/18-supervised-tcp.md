# M18 — A supervised TCP service

The server runs one actor per connection. They share the stable driver-service PID from M17. If the C driver exits inside a request, the requesting client receives one error. Another client can use its existing socket to call the replacement, and new clients can still dial the original listener.

## Run it on 9front

From the project root:

```rc
mk tests || exit build
awk '$3=="4u"{printf "%s!0",$1; exit}' /net/ipselftab |
	./nervous -I -O -D -P -L lib -r examples/tcp_driver.nv demo
```

The demo prints its bound numeric address on stdout and serves until DEL. It launches the test driver in `good` mode, which complements every payload byte. For example, send the three bytes `00 01 00` and expect `00 00 01 ff`. The `main` entry launches `./driver` with no arguments. Both entries allow one replacement. Applications can call `serve(output, files, ports, address, driver, args, restarts)` to supply their own configuration. [Server source](../examples/tcp_driver.nv)

## Wire protocol

A request consists of a two-byte unsigned big-endian length followed by 0–4094 payload bytes. A reply begins with a status byte, then a two-byte big-endian length and the payload. Status 0 carries a successful driver reply. Status 1 has length zero and reports a failed driver call. The caller can send another request on the same connection. An oversized length or EOF inside a frame ends that session. The handler waits for the entire frame before calling the driver and never resubmits it.

## Socket ownership

The announcing actor alone calls `tcp.tcpaccept_offer(files, listener)`. The successful result is `${'ok, incoming, path}`. The listener keeps the accepted control file open while a monitored handler opens the data path for reading and writing. On acknowledgement or early handler death, the listener closes `incoming`. The handler owns its own data handle, so its exit also releases that handle. Existing users of `tcp.tcpaccept` still get a data PID owned by the caller.

The example admits four active handlers, leaving room in the file-service pool for handoff. Additional clients wait for a slot. Handlers read independently. M17 serializes their driver calls, so a stalled driver can delay other requests. The M19 `timed` entry allows a stalled generation to expire. [Driver deadlines](19-driver-deadlines.md) DEL interrupts the entire VM, including a driver blocked in a request.

## Regression and evidence

Real TCP clients A and B each complete a request before A causes the driver to journal its next request and exit. The probe checks the journal and wire error, reuses B, dials C, then checks a further success on A. It also covers a split header, maximum-sized payload, malformed and truncated frames, and reuse of a handler slot. At shutdown the replacement driver publishes its native PID from inside a blocked request. The probe snapshots the VM's descendants by parent PID, sends group DEL, and checks that every observed PID disappears, including workers with private note groups.

The aggregate runs the server from source and saved bytecode at one, two and four schedulers. [Focused rerun](../tests/README.md#supervised-tcp-service) · [Guest checkpoint](../bench/runs/m18-tcp-service/summary.txt)

A finite whole-frame deadline also permits a handler to reclaim its socket when a client stops sending. [M20](20-frame-deadlines.md)
