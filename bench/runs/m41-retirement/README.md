# Counter retirement over SSH

On 2026-12-17, a window of **8** achieved 97% of the best median
throughput with 676 bytes of combined log data. The 16-write window
used 1,276 bytes. Its advantage over 8 was only 2.7% and the ranges
overlap. Start with 8 for a long-lived connection. Keep the default
of 1 when minimizing replay and retained state matters most.

| Writes per retirement | Median adds/s | Range | Relative to 1 | Outbox bytes | Journal bytes |
|---:|---:|---:|---:|---:|---:|
| 1 | 40.2 | 39.9 to 41.2 | 1.00x | 75 | 76 |
| 4 | 68.2 | 65.4 to 71.5 | 1.70x | 225 | 151 |
| 8 | 76.2 | 72.9 to 79.1 | 1.90x | 425 | 251 |
| 16 | 78.2 | 64.3 to 79.5 | 1.95x | 825 | 451 |
| 32 | 76.8 | 75.9 to 77.3 | 1.91x | 1625 | 851 |

## Method

The [benchmark](../../retirement.nv) ran a single client on limb
(9front/arm64) against one supervised writer on zombie (9front/amd64)
over a single pinned SSH connection with ML-KEM-768/X25519. The server
allowed up to 32 receipts per client in every trial. Only the client's
retirement interval changed. Each add still waited for its own reply
and recorded its outcome locally. The benchmark uses the ordinary
client API, including reopening and replaying the outbox on every call.

Warm up with one add and a checkpoint. Run five rounds, rotating the
order by one slot each round. Each trial starts and ends compacted.
Divide 64 by the combined seconds for 64 sequential adds and the final
explicit compact, then take the median of the five rates. The range
shows the lowest and highest rates. All automatic retirements are in
the add interval. On limb, `/dev/bintime` measures both intervals.
Setup, SSH negotiation, file-size probes and verification reads are
outside them. [Raw samples](limb-zombie.tsv) are in execution order.

A 64-write trial sends 64 add calls plus 64, 16, 8, 4 or 2 retirement
calls respectively. The largest benefit comes from eliminating most of
the extra round trips and checkpoints. Beyond 8, there are few left
to eliminate and each outbox replay has more records to read. This
experiment measures their combined effect.

The table gives logical file lengths with the last batch full, before
the final compact. Each additional settled add costs 50 bytes on limb
and 25 on zombie. All 25 trials returned to 25 and 51 bytes after
compaction. These lengths exclude staging files and filesystem block
rounding. Both value and version were checked before and after each
drain and ended at 1,601. The receiver and backend exited cleanly.

## Reproduce

Follow the [receiver instructions](../../../milestones/33-authenticated-streams.md#reproduce).
From the Nervous root on limb, supply the numeric peer and local
receiver path.

```rc
mk nervous
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -batch
```

Each `'batch` tuple contains the columns in the TSV in order. Omit
`-batch` for the separate [disconnect and restart checks](../../../milestones/41-actor-services.md#batched-retirement).
