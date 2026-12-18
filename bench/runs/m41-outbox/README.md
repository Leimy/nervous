# Long-lived counter client

The largest tested window, 32 writes per retirement, reached 83.5
adds/s with a client actor on limb and the writer on zombie. The actor
won all ten pairs at both 16 and 32. At 8 the median paired gain was
only 2.4% with six wins. There was no clear benefit at 1 or 4.

For a sustained stream on this LAN, use the [client actor](../../../docs/actor-services.md#keeping-the-outbox-open)
with a 32-write window when the extra receipts are acceptable. Its
full-window outbox and journal take 1,625 and 851 bytes respectively
for one client. The corresponding figures at 8 are 425 and 251 bytes.
Both modes record every intent and definitive outcome individually.
The one-shot client remains the default.

## Limb to zombie over authenticated SSH

On 2026-12-17, limb (9front/arm64) connected to zombie (9front/amd64)
with the pinned SSH fixture. Each row summarizes ten adjacent pairs.
The gain compares the two rates within each pair before taking the
median. Separate rate medians can give a different impression,
especially at 4 and 8 where the LAN timings varied widely.

| Retirement window | Reopen adds/s | Actor adds/s | Median paired gain | Saved us/add | Actor wins |
|---:|---:|---:|---:|---:|---:|
| 1 | 39.1 | 37.9 | -0.5% | -87.2 | 5/10 |
| 4 | 59.0 | 67.8 | 0.5% | 73.3 | 5/10 |
| 8 | 70.0 | 74.6 | 2.4% | 419.1 | 6/10 |
| 16 | 67.7 | 75.0 | 10.1% | 1196.9 | 10/10 |
| 32 | 75.5 | 83.5 | 12.0% | 1490.0 | 10/10 |

## Local control on limb

Two Nervous VMs on limb used a duplex pipe. Only the transport and
placement differ from the [LAN run](limb-zombie.tsv). [Local samples](pipe.tsv)

| Retirement window | Reopen adds/s | Actor adds/s | Median paired gain | Saved us/add | Actor wins |
|---:|---:|---:|---:|---:|---:|
| 1 | 960.5 | 1025.8 | 6.8% | 66.1 | 9/10 |
| 4 | 1595.7 | 1851.0 | 16.4% | 88.3 | 9/10 |
| 8 | 1712.5 | 2141.4 | 24.8% | 115.9 | 10/10 |
| 16 | 1653.0 | 2317.6 | 40.4% | 174.7 | 10/10 |
| 32 | 1420.5 | 2410.3 | 69.8% | 289.6 | 10/10 |

The local result shows how the cost of replay grows with the window.
The actor still pays for compaction, but it skips reopening and scanning
the growing log between checkpoints. At 32 the LAN saving of 1.49 ms
per add exceeds the 0.29 ms measured locally. The measurements include
transport and scheduling effects. They cannot attribute that entire
LAN difference to local file operations.

## Method

The [benchmark](../../retirement.nv) runs both clients in the same
Nervous VM. One client reopens and replays the outbox on every
operation using `run_batch`. The other starts one actor per 64-write
sample, replays once and keeps the descriptor across requests. They
share the same state transitions, file format, single writer on the
server and client ID 73. The server allows 32 live receipts per client.

All pairs use one warm stream. The first add and drain are untimed.
Each window appears once per round in rotating order. Reopen goes
first in odd rounds and the actor goes first in even rounds. Ten rounds
give each method five turns going first at each size. Each sample
begins with compacted files, writes 64 sequential adds and explicitly
drains the last batch. Timing on limb uses `/dev/bintime` and includes
automatic retirements, final compaction and all per-call client work.
It excludes connection setup, actor startup and shutdown, verification
reads and file-size probes. The actor's local request and reply are
included. This measures steady state on one stream with no pipelining.

Compute elapsed nanoseconds as `adds_ns + final_compact_ns`. The rate
columns give the median of `64e9 / elapsed` for each method. Within
each matched pair, compute the percentage as
`100 * (reopen_elapsed / actor_elapsed - 1)` and the saving in
microseconds as `(reopen_elapsed - actor_elapsed) / 64000`. Report
their medians. A negative saving means the actor took longer.

Before and after each drain both clients check value, version and log
lengths. The actor also compares the in-memory sequence and outcome
with a fresh replay after shutdown. Peak outbox and journal lengths
are `25 + 50 * window` and `51 + 25 * window` bytes. Every drain
returns them to 25 and 51 bytes. Final value and version are 6,401.

## Reproduction

Build the receiver using the [M33 instructions](../../../milestones/33-authenticated-streams.md#reproduce).
From the Nervous root on limb, set the numeric peer and the local
receiver path for your environment.

```rc
mk nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -actor
```

Omit `-actor` for the [restart regression](../../../milestones/41-actor-services.md#long-lived-client).
Use `-batch` to repeat the earlier [reopen-only test](../m41-retirement/README.md).

For the local control use a fresh directory on limb.

```rc
root=`{pwd}
work=/tmp/nervous-outbox-$pid
mkdir $work && cd $work || exit directory
$root/nervous -L $root/lib -c $root/bench/retirement.nv >bench.nvb || exit compile
touch counter.journal counter.pending client.outbox || exit files
@{alarm 120 $root/nervous -O -D -X bench.nvb paired <[0=3] >[1=3] >[3=]} |[3=3] alarm 120 $root/nervous -O -D -X bench.nvb server <[0=3] >[1=3] >[3=]
```

Each emitted tuple corresponds to one TSV row in execution order.
