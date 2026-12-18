# Persistent RPC channels

On 2026-12-17, channel reuse won all 32 pairs on the limb to zombie
LAN. Depth eight rose from 349.2 to 695.6 durable adds/s with 49
busy retries on fresh routes and zero on reused routes. At depth four
reuse already exceeded depth eight with fresh routes.

## Limb to zombie

Limb ran a 9front/arm64 client. Zombie ran a 9front/amd64 server over
one pinned SSH connection. [LAN timings](limb-zombie.tsv)

| Depth | Fresh adds/s | Reused adds/s | Speedup | Busy retries fresh / reused | Reuse wins |
|---:|---:|---:|---:|---:|---:|
| 1 | 81.6 | 172.5 | 2.11x | 0 / 0 | 8/8 |
| 2 | 148.0 | 307.7 | 2.08x | 0 / 0 | 8/8 |
| 4 | 225.4 | 490.5 | 2.18x | 0 / 0 | 8/8 |
| 8 | 349.2 | 695.6 | 1.99x | 49 / 0 | 8/8 |

Opening eight channels sequentially took a median 41.0 ms. If a
single 256-write sample at depth eight pays all eight opening costs,
the median is 625.9 adds/s. The warm add phase alone reached 941.8
adds/s at depth eight. The table includes durable retirement.

Each outbox actor has a dedicated route throughout a persistent block,
even at lower depths. The controls use a new route on every request.
Reusing routes avoids repeated lookup round trips and waiting for slots
to be reclaimed. Zero retries here does not guarantee immediate
admission. With all eight channels reserved, a ninth user can get
`'busy`. Applications sharing a session should reserve fewer channels
or pool them across independent clients.

## Local pipe on limb

Two VMs ran the same bytecode through a duplex pipe. Opening eight
channels took a median 0.90 ms. [Local timings](pipe.tsv)

| Depth | Fresh adds/s | Reused adds/s | Speedup | Busy retries fresh / reused | Reuse wins |
|---:|---:|---:|---:|---:|---:|
| 1 | 2146.7 | 4179.3 | 1.95x | 0 / 0 | 8/8 |
| 2 | 2165.4 | 4179.4 | 1.93x | 0 / 0 | 8/8 |
| 4 | 2281.8 | 4421.5 | 1.94x | 0 / 0 | 8/8 |
| 8 | 2491.7 | 4725.2 | 1.90x | 0 / 0 | 8/8 |

## Method

[Pipeline driver](../../pipeline.nv) on stock Nervous, one scheduler
per VM, eight client IDs, eight durable outboxes, a 32-write window and
one supervised writer. Warm up with one add and one retirement per
client. Each of eight rounds runs both modes in the same depth order.
Rotate the depth order over four rounds and alternate which mode goes
first. Keep one connection open throughout. All depths use the same
clients and perform the same work.

Each depth times 256 adds, then eight serial retirements. Divide 256
by their combined elapsed seconds from limb's `/dev/bintime`. Report
median rates over eight rounds and the ratio of those medians. Busy
counts sum all retries, including retirement. A busy add uses the
same logged ID on retry. Verification reads, SSH negotiation, opening
and closing the eight reusable channels are outside both timed phases.
The TSV repeats the eight-channel opening cost across the four depths
in each persistent block. Count it once per block.

Every sample checks all eight client sequences and the server value
and version. Both server fields end at 16,392. Final sizes are 25 bytes
per outbox and 114 bytes for the journal. The LAN driver checks for
remaining workers and Broken processes. The driver with `-pipeline`
still runs the [original control](../m41-pipeline/README.md).

## Reproduce

Build the SSH receiver using the [M33 instructions](../../../milestones/33-authenticated-streams.md#reproduce).
Run from the Nervous root on limb with the numeric peer and receiver
path. Both peers must support the persistent channel extension.

```rc
mk nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -channels
```

Omit `-channels` for the [failure and restart checks](../../../milestones/41-actor-services.md#persistent-rpc-channels).
For the pipe control, follow the [local instructions](../m41-pipeline/README.md#reproduce)
with entry `channels` in place of `client`. Use a fresh directory.
