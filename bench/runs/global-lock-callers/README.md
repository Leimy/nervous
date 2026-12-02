# Global lock callers on four schedulers

Eight independent ten-actor rings ran on limb with normal placement and stealing enabled. The local-send baseline uses the global gate for remote sends. The destination-shard build routes ordinary remote sends to the receiving shard. Mean missed global acquisition time went from 674.6 → 910.7 scheduler-ms per run. Standalone shard wait went from 28.4 → 325.3 scheduler-ms. The two changes sum to +532.9 scheduler-ms.

The largest change was the idle-entry recheck that found local work. It accounted for 97% of global wait on the destination-shard build. Wait on entries that reached a steal attempt fell by 12.7 scheduler-ms in aggregate. Backlog kicks contributed less than 0.1 scheduler-ms on either build.

## Wait by caller

Values are arithmetic means across 20 measured blocks, so the changes add up to the mean paired global difference (+236.0 scheduler-ms, positive in 15 of 20 pairs). Calls include uncontended acquisitions. Wait counts only contended physical QLocks, including acquiring the individual shards behind the gate. It includes time to be scheduled again. Multiple schedulers can wait concurrently.

| Caller or idle-entry outcome | Before calls | After calls | Before ms | After ms | Change ms |
|---|---:|---:|---:|---:|---:|
| idle_recheck | 27,131 | 84,704 | 90.34 | 886.60 | +796.25 |
| steal_won | 2,320 | 393 | 23.02 | 4.27 | -18.75 |
| steal_missed | 11,363 | 9,775 | 0.99 | 7.06 | +6.07 |
| idle_return | 11,363 | 9,775 | 1.89 | 9.38 | +7.49 |
| kick | 23 | 3 | 0.09 | 0.00 | -0.09 |
| send | 118,857 | 0 | 553.11 | 0.00 | -553.11 |
| spawn | 88 | 88 | 1.91 | 1.75 | -0.15 |
| reap | 89 | 89 | 3.28 | 1.60 | -1.68 |
| stopping | 0 | 0 | 0.00 | 0.00 | +0.00 |
| other | 0 | 0 | 0.00 | 0.00 | +0.00 |

Each idle-entry acquisition is charged to exactly one outcome. `idle_recheck` found dispatchable local work under the gate. `stopping` found shutdown. `steal_won` and `steal_missed` reached the victim scan; both inherit the acquisition wait that preceded the scan. The scan itself takes no additional global lock. `idle_return` is reacquisition after the semaphore wait. `kick` is the backlog check that can wake a potential thief. These timings measure acquisition, not time holding the locks, scanning victims or sleeping.

## Wall time and checks

Probe-off median wall time was 302 → 363 ms. The destination-shard build was slower in 20 of 20 paired runs. Probe-on medians were 334 → 422 ms. Every trial returned 400,000 hops, delivered all 440,096 sends, and completed all 89 processes without a fault. Each scheduler's caller counts and waits reconciled exactly to its existing global totals. Successful steal counts matched the scheduler's own statistics.

## Reproduction

Start with two scratch copies of the destination-shard working tree. Apply [before.patch](before.patch) in one and [after.patch](after.patch) in the other with `patch -p1`. The baseline patch restores the prior local-only send path and prior idle-mask protocol. Build each with `mk nervous` on limb. Place the resulting executables at `before/nervous` and `after/nervous` under a common guest directory. From the project root, compile `./nervous -c bench/runs/independent-rings/manyrings.nv` once, redirecting stdout to `rings.nvb` in that directory.

Run the [collector](measure.py) on the host, giving the absolute guest directory as its argument. Block zero warms each condition. The next 20 blocks randomize probe order and pair the builds in randomized order for each probe setting. The [trial records](trials.tsv) include warm-up and probe-off controls. The [per-scheduler counts and times](callers.tsv) cover probe-on runs. Run [summary.py](summary.py) in the output directory to reproduce the grouped table.
