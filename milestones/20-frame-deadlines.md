# M20 — Whole-frame deadlines for TCP clients

The supervised TCP server admits four handlers. A peer that sends half a header can otherwise occupy one indefinitely. Set the optional final argument to bound the time each handler spends waiting for a complete request. In this example the driver gets one second per dispatch and each client gets two seconds per frame. Run from the project root with a framed executable named `./driver`.

```rc
awk '$3=="4u"{printf "%s!0",$1; exit}' /net/ipselftab |
	./nervous -I -O -D -P -L lib -r examples/tcp_driver.nv timed 1 1000000000 2000000000
```

The wait begins when the handler starts reading the two-byte header, including time before the first byte. It covers the entire payload, up to 4094 bytes. Receiving bytes never extends the deadline. After writing a reply, the handler starts a fresh wait. Driver queueing, dispatch and reply writes occur outside the frame timer. Existing entry points default to unlimited frame time. The source-level `serve` accepts a final duration of zero through 10¹⁸ nanoseconds or `'infinity`. Zero gives the waiting handler one immediate mailbox scan.

With a finite deadline, a monitored reader assembles one frame. A completion already available to selective receive wins. On expiry the socket-owning handler sends the native close message, waits for the reader’s monitor notification and exits. The listener can then admit another client. A peer sees its connection close. A partial frame never reaches the service, and expiry consumes no driver restart budget. Scheduling and cleanup can delay when a peer observes closure.

## Guest acceptance

Four peers complete an initial exchange. Three then stall in the header, across the header-to-payload transition, or in a trickled payload. The fourth keeps exchanging frames. A fifth submits a request while the slots are full. Before a sliding deadline could expire, the probe checks that three of the four original native TCP data workers have disappeared. It verifies closure on each stalled socket, replies on the fourth and fifth sockets, a maximum-size round trip, and the exact driver journal `abcdhhhqkvm`. The driver PID survives with restart budget zero.

The aggregate includes this case for source and saved bytecode at one, two and four schedulers. [Rerun instructions](../tests/README.md#tcp-frame-deadlines) · [Guest checkpoint](../bench/runs/m20-frame-deadlines/summary.txt)


The probe uses elapsed milliseconds from a single fast-tick baseline for the 600, 1250, 1700 and 2600 ms offsets. The snapshot must show exactly one of the four original workers alive at or after 2600 ms and strictly before 3250 ms. Both the three-field and four-field kernel bintime layouts expose the counter and frequency.
