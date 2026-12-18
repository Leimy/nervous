# Retiring eight clients in one RPC

The grouped request cut median retirement time from 91.62 to
15.03 ms across 64 LAN pairs. It won the retirement phase in every
pair and the full 256-add sample in 62. Both modes had zero busy
retries. All figures include installing the eight local checkpoints.

## Limb to zombie

Limb ran the ARM64 client and zombie ran the AMD64 writer. The
table pools 16 pairs per depth from [one SSH connection](limb-zombie.tsv)
and a [fresh run](repeat.tsv) with separate state and keys.

| Depth | Serial adds/s | Grouped adds/s | Gain | Serial retirement ms | Grouped retirement ms | Wins |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 151.4 | 160.1 | 5.7% | 89.51 | 15.16 | 16/16 |
| 2 | 261.8 | 287.9 | 10.0% | 91.19 | 15.04 | 16/16 |
| 4 | 424.4 | 502.3 | 18.4% | 94.22 | 15.19 | 15/16 |
| 8 | 603.5 | 874.7 | 44.9% | 92.06 | 14.97 | 15/16 |

At depth eight, the first run rose from 585.4 to 861.0 adds/s
(+47.1%). Its add phase alone varied from 744.2 to 908.0 adds/s
between modes. In the repeat the add rates were closer (914.4 and
923.8), and complete throughput rose from 690.5 to 874.7 (+26.7%).
Holding each pair's add time equal gives an estimated 23.4% gain
at depth eight. Budget roughly a quarter more throughput there.
The most consistent saving across depths is about 77 ms per group.

## Local duplex pipe

Two Nervous VMs on limb used the same bytecode with a local pipe.
[Raw timings](pipe.tsv) include eight pairs per depth and zero busy
retries. Grouping also saves work locally. The serial path repeatedly
copies the other clients' live receipts while replacing the journal.

| Depth | Serial adds/s | Grouped adds/s | Gain | Serial retirement ms | Grouped retirement ms | Wins |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 4140.4 | 5134.7 | 24.0% | 14.31 | 2.32 | 8/8 |
| 2 | 4147.4 | 5112.3 | 23.3% | 14.28 | 2.30 | 8/8 |
| 4 | 4457.7 | 5535.1 | 24.2% | 14.29 | 2.35 | 8/8 |
| 8 | 4707.6 | 6115.6 | 29.9% | 14.31 | 2.30 | 8/8 |

## Method

[Pipeline driver](../../pipeline.nv) on 2026-12-17, one scheduler per
VM. Eight client actors on limb keep separate outboxes and share a
single authenticated connection to one supervised writer on zombie.
Warm up with one add and one individual retirement per ID. Hold the
same eight persistent RPC channels open for the entire comparison.

Each sample issues 32 adds per client at the indicated concurrency,
then waits for retirement, including eight serial outbox installations.
The serial control runs the existing individual compact workers and
installs eight server checkpoints. Grouped retirement collects eight
cutoffs, uses one existing channel and installs one server checkpoint.
The comparison includes the different local coordination costs.

Each of eight rounds per run exercises both modes at the same four depths.
Rotate the depth order every round and alternate the leading mode.
Measure elapsed time on limb with `/dev/bintime`. Divide 256 by
combined add and retirement seconds per sample. Tables report median
rates, the percentage change between medians, median retirement
milliseconds and paired throughput wins. Busy counts include retries
in either phase. Connection setup, channel creation, verification
reads and teardown are outside the timers.

Check all eight outbox cursors and both server fields after each
sample. Final value and version must equal 16,392 including warmup.
Expect a 114-byte sealed journal, eight 25-byte outboxes and empty
staging files. The SSH driver audits worker exit on zombie.

To estimate the effect of retirement alone, use the mean of the
two add times in each matched pair for both arms. Divide that
common time plus serial retirement time by the same common time
plus grouped retirement time. Report the median ratio at depth
eight. This is a sensitivity check using measured durations.

## Reproduce

Build the receiver using the [M33 instructions](../../../milestones/33-authenticated-streams.md#reproduce).
From the project root on limb, supply the numeric peer address and
the receiver path. Both ends need the new counter protocol.

```rc
mk nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -groups
```

Omit `-groups` for the [recovery test](../../../milestones/41-actor-services.md#grouped-retirement).
For the [local pipe control](../m41-pipeline/README.md#reproduce),
use a fresh directory and the entry `groups` in place of `client`.
