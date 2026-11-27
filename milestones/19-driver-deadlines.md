# M19 — Deadlines for supervised driver calls

A C driver can accept a request and never answer. A supervisor with a finite deadline can retire that driver generation, report the timeout to the caller, and use its existing restart budget to serve the next request. The service PID stays stable.

## Using the library

```nervous
service = port_service.start(ports, "./driver", ${}, 1, 1000000000);
answer = port.call(service, "request");
```

The final argument is a duration in nanoseconds. Both `start` and `start_events` accept it. The four-argument forms select `'infinity`. A deadline applies to each dispatched request. A request waiting in the supervisor’s mailbox gets its own full duration when dispatched. Startup of the assigned generation can consume part of that duration.

The supervisor uses ordinary selective receive. A matching reply already in its mailbox wins. On expiry it sends an abort to the generation, waits for its monitor notification, discards any reply that raced the abort, and sends `${'error, 'timeout}` to the caller. Generation exit cancels the owned native driver. The call may already have had an external effect. The supervisor never replays it. A later request can start a replacement if budget remains. After exhaustion, later calls return `${'error, 'restart_limit}`.

Duration zero performs one immediate mailbox scan. A finite duration bounds the wait for a reply after dispatch. Scheduling and cleanup can delay the caller’s notification. An application that only times out its own receive leaves the driver operation pending.

## Running the TCP server

From the project root with a framed executable at `./driver`, supply a numeric guest address on stdin and choose the restart count and timeout on the command line:

```rc
awk '$3=="4u"{printf "%s!0",$1; exit}' /net/ipselftab |
	./nervous -I -O -D -P -L lib -r examples/tcp_driver.nv timed 1 1000000000
```

The server prints the bound address. The TCP peer receives the existing failure frame `01 00 00` on expiry and can submit a new request on the same socket. The `main` and `demo` entries use the unbounded policy. [Server wire protocol](18-supervised-tcp.md)

## Guest acceptance

Client A submits a request that the driver journals before blocking. Client B sends while the old native PID still exists. The probe checks A’s error, B’s successful reply, another success on A, a new connection C, exactly one journal entry, and disappearance of the stalled driver while the VM is still serving. The library fixture checks the precise timeout result for an event-enabled service, a successful replacement, exhaustion after the second stall, and rejection of invalid durations.

The port and TCP fixtures run through the aggregate regression suite. The TCP fixture exercises source and saved bytecode at one, two and four schedulers. [Focused reruns](../tests/README.md#supervised-driver-deadlines) · [Full guest checkpoint](../bench/runs/m19-driver-deadlines/summary.txt)

The TCP server accepts an additional whole-frame timeout after the driver timeout. Each handler starts a fresh wait when ready for its next header. [TCP frame deadlines](20-frame-deadlines.md)
