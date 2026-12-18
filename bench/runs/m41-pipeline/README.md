# Pipelining durable counter requests

On 2026-12-17, eight independent clients sharing one authenticated
SSH connection reached **364.6 durable adds/s**, 4.25 times the
depth-one result. Every increase in depth won in all eight LAN rounds.
Depth four left half the channels available and had no busy responses.
Use it as a starting point on a shared stream. Depth eight was fastest
on this dedicated connection and required 33 retries for 2,048 adds.

## Limb to zombie

Limb ran the clients on 9front/arm64. Zombie ran the writer on
9front/amd64 over the pinned hybrid SSH fixture. [Raw LAN samples](limb-zombie.tsv)

| Depth | Adds/s including retirement | Relative to 1 | Range | Adds/s before retirement | Retirement ms | Busy retries |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 85.7 | 1.00x | 73.2 to 87.9 | 90.2 | 136.9 | 0 |
| 2 | 154.7 | 1.80x | 141.8 to 157.2 | 168.9 | 139.1 | 0 |
| 4 | 235.9 | 2.75x | 230.6 to 243.3 | 271.1 | 140.2 | 0 |
| 8 | 364.6 | 4.25x | 354.0 to 422.3 | 452.0 | 133.2 | 33 |

## Duplex pipe on limb

Two Nervous VMs connected through a local pipe ran the same saved
bytecode. [Raw pipe samples](pipe.tsv)

| Depth | Adds/s including retirement | Relative to 1 | Range | Adds/s before retirement | Retirement ms | Busy retries |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 2184.3 | 1.00x | 2058.9 to 2198.4 | 2531.3 | 16.1 | 0 |
| 2 | 2220.4 | 1.02x | 2153.3 to 2234.7 | 2578.8 | 16.1 | 0 |
| 4 | 2316.2 | 1.06x | 1966.4 to 2365.6 | 2711.1 | 16.2 | 0 |
| 8 | 2459.6 | 1.13x | 2335.3 to 2553.7 | 2917.6 | 16.2 | 0 |

The 13% local increase is much smaller than the LAN gain. Overlap
lets independent callers use time otherwise spent waiting for network
replies. The writer still serializes updates. At depth eight serial
retirement costs about a fifth of the measured LAN interval. The
add-phase rate alone would overstate sustained throughput.

## Method

Use [bench/pipeline.nv](../../pipeline.nv) with stock Nervous, one
scheduler per VM, one warm authenticated connection and one supervised
writer. Eight long-lived client actors each own a different ID and
outbox. Each actor allows one unresolved add. Depth limits the number
of active clients. As one finishes its 32 adds, the next starts. At
depth one the eight actors run in turn. All depths use the same eight
IDs and perform exactly 256 adds and eight retirements per sample.

Warm up by adding and retiring once for every ID. Rotate the order
over eight rounds so each depth occurs twice in each position. Time
the adds on limb with `/dev/bintime`, then time the same eight serial
retirements. Connection setup, initialization and verification reads
are outside both intervals. Each trial checks every sequence, value
and version. The last sequence per client is 1,025. Value and version
both finish at 8,200. The LAN driver checks eight 25-byte outboxes and
a 114-byte journal containing a checkpoint and eight retired prefixes.

For each sample compute `256e9 / (adds_ns + retire_ns)` for full
throughput and `256e9 / adds_ns` for the add phase alone. Tables show
the medians of eight samples, the range of full rates and the ratio
to the depth-one median. Retry counts are totals. A busy add retries
its logged intent using `'resume`. A busy retirement repeats `'compact`.
Both retries are bounded and charged to the appropriate interval.

## Limits

The stream has eight channels. At depth eight the benchmark uses all
of them and issues verification reads only after the writes finish.
Keep capacity for other users of a shared session.

The first local prototype also overlapped eight retirements and hit
`system_limit` during a drain. There are 16 file handles per VM
(`NvFilemax`). Two stream handles, one clock and eight open outboxes
leave five. Each concurrent compaction can need an extra staging
handle. Serializing the drain keeps file use bounded, makes the
checkpoint workload identical and includes its cost at every depth.
No runtime limits were changed.

## Reproduce

Build the receiver with the [M33 instructions](../../../milestones/33-authenticated-streams.md#reproduce).
From the Nervous root on limb, supply the numeric peer and the path
to the cross-built receiver on limb.

```rc
mk nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -pipeline
```

Omit `-pipeline` for the [four-write restart test](../../../milestones/41-actor-services.md#independent-writes).
To repeat the pipe control, use a fresh directory.

```rc
root=`{pwd}
work=/tmp/nervous-pipeline-$pid
mkdir $work && cd $work || exit directory
$root/nervous -L $root/lib -c $root/bench/pipeline.nv >bench.nvb || exit compile
touch counter.journal counter.pending || exit files
for(i in 1 2 3 4 5 6 7 8) touch $i.client.outbox || exit lane
@{alarm 120 $root/nervous -O -D -X bench.nvb client <[0=3] >[1=3] >[3=]} |[3=3] alarm 120 $root/nervous -O -D -X bench.nvb server <[0=3] >[1=3] >[3=]
```

Each `'pipeline` tuple gives the TSV columns in execution order.
