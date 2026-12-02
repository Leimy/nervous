# When local work appears during idle entry

On limb, a shard-local precheck found work in 307 of 2,940,385 measured idle entries (0.0104%). In 2,621,561 entries the queue was empty at the precheck and dispatchable work was present after acquiring the machine gate and all shards. All of those acquisitions encountered contention and all saw the local enqueue counter advance. Of the entries that ultimately found work, 99.9883% became ready between the observations.

| Ready under the local shard | Dispatchable under all shards | Entries | Entries encountering a contended lock |
|---|---|---:|---:|
| No | No | 318,517 | 102,689 |
| No | Yes | 2,621,561 | 2,621,561 |
| Yes | No | 0 | 0 |
| Yes | Yes | 307 | 307 |

The observer takes the owner shard immediately before requesting the gate, saves the enqueue count, and reads queue readiness. A nonempty queue with no outstanding collector is sufficient to resume dispatch. No sample encountered an outstanding collector or a stop. The observer releases the shard, then takes the machine gate and every shard in production order. A failed try on any QLock is followed by normal blocking acquisition. Under all shards it runs the existing dispatchability test. The interval includes the short handoff after releasing the local shard and acquisition of the complete lock set. These samples do not identify the particular QLock held when a message arrived. The added local lock also changes the timing, so the counts describe the observed build.

## Does the early return help?

A separate scratch build performs just the shard-local check, returns to dispatch on a hit, and otherwise uses the ordinary idle protocol. Across 30 paired normal-placement four-scheduler runs, stock and early-return median times were 371 and 366 ms. The early-return build was faster 17 times, tied once and slower 12 times. Its mean paired difference was −1.1 ms (approximate 95% paired-block bootstrap interval −9.9 to +8.6 ms). The timing gives no reproducible throughput benefit. The median observed run had only ten already-ready entries. An extra shard acquisition on every idle entry is a poor trade for that opportunity on these rings.

Each block randomized stock, observe-only and early-return run order. Block zero was warm-up and is retained in the raw files. Every one of the 93 trials completed all 89 processes, returned 400,000 hops and accepted 440,096 messages with zero drops. Production sources and placement policy were unchanged.

## Reproduce

From three scratch copies of the destination-shard source, build stock unchanged and apply the [observer patch](observe.patch) and [early-return patch](recheck.patch) separately with `patch -p1`. Run `mk nervous` in each on limb. This observer is specific to the sharded four-scheduler build. Put the three executables in `stock`, `observe`, and `recheck` subdirectories of a guest directory. Compile `./nervous -c bench/runs/independent-rings/manyrings.nv` once and save stdout as `rings.nvb` in that directory. From a host output directory run the [collector](measure.py) with the absolute guest directory as its argument. The [timings](runs.tsv) and [per-scheduler observations](samples.tsv) are summarized by [summary.py](summary.py).
