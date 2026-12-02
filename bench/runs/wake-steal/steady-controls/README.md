# What sender assistance costs on continuous rings

The earlier 5.0% steady-ring throughput loss did not reproduce on limb. With the original two-mode implementation rebuilt, median wall time went from 360 to 365 ms, and the median *within-pair* throughput change was −0.4% (95% interval −3.3% to +2.1%). Sender assistance won exactly 30 of 60 pairs. Separately, isolating the sleep timestamps, send checks and transfer in a five-mode binary showed no consistent throughput penalty for any one stage. The runs still allow a small steady-state cost. [Original burst and steady results](../README.md)

## Measurements on arm64 limb

Eight independent ten-actor rings ran continuously on four schedulers. Every invocation returned 400,000 useful hops, completed all 89 actors without a fault and accounted for 440,096 sends with zero drops. Wall time covers actor creation, the ring traffic and shutdown. The same saved module was used throughout (SHA-1 `99de47214f3f1abcab1a90392d645ae6434d4b3c`).

| Mode | Work added | Median wall, ms | Median M hops/s |
|---|---|---:|---:|
| base | Sender assistance disabled | 368.0 | 1.087 |
| stamp | Publish and clear the idle timestamp on each wait | 367.0 | 1.090 |
| check | Also check the remote receiver and the 5 ms idle threshold | 364.5 | 1.097 |
| gate | Also acquire all shards and revalidate the candidate, leaving its queue alone | 368.5 | 1.085 |
| sender | Also transfer the eligible actor to the sender | 362.0 | 1.105 |

The check-only mode was +0.7% versus base (95% interval −2.4% to +3.4%). Full sender assistance was −0.3% versus check-only (−1.6% to +3.3%) and +1.6% versus base (−1.1% to +3.2%). None of these comparisons resolved a repeatable cost. Median paired changes can differ from ratios of the table medians.

The five-mode run used one binary with diagnostic counters compiled out. Each of the 60 measured blocks ran every mode once. A ten-block crossover balanced each mode's position and its immediate predecessors within blocks. A separate 60-pair series rebuilt the [original two-mode switch](../validate.py) and used balanced AB/BA order. Each series discarded block zero. Percentages are medians of within-block throughput changes. Intervals are the 2.5th and 97.5th percentiles of 10,000 paired bootstrap resamples. The intervals describe run-to-run variation within each series on this VM.

## How often the sender acts

Across 20 sender-mode steady runs there were **183,612 candidate age checks, 12 gate entries and 9 transfers** for 8,801,920 sends. Eleven runs moved no actors. Each of the other nine moved one. By comparison, a single positive-control invocation with 40 ms gaps and 40,000 hops per burst made 254 transfers in 572,312 sends, completing all 89 actors with zero drops. This verifies that the diagnostic measured a live path. It also explains why this steady fixture has little leverage for measuring the cost per transfer.

The counting binary uses one padded group of counters per scheduler. The first count is a remote send that woke a waiting, off-CPU actor and observed a nonzero destination idle timestamp. The second is an observed episode at least 5 ms old. The third counts requests for the global gate. The fourth counts targets that still satisfy the outer PID, owner, signal and idle-episode checks under that gate. The fifth counts successful transfers through the existing runnable and GC checks. Counters were collected in 20 additional balanced blocks. Timing estimates come from the separate counter-free series.

The burst benefit and steady cost answer different questions. The earlier burst experiment measured the workers that had to wake, while a continuous ring rarely meets the 5 ms condition. The next workload should include both idle intervals and service traffic. A four-scheduler server in the existing local journaled-counter benchmark would measure end-to-end scheduled-request-to-reply p95 and p99, including queueing and I/O. Its current one-scheduler server cannot exercise a cross-scheduler assist. [Counter workload](../../../counter-load.md)

## Reproduce

Start with fresh scratch trees. Apply [sender.patch](../sender.patch) at the tree root, run [markers.py](../../idle-bursts/markers.py) with the tree path, then run [modes.py](modes.py) with that path. For the counting binary, add `--counts` to modes.py. For the original two-mode control, use [validate.py](../validate.py) in place of modes.py. Build each with `mk nervous` on the guest. Prepare manyrings.nvb and burst.nvb with the stock compiler's `-c` option using [manyrings.nv](../../independent-rings/manyrings.nv) and [bursts.nv](../../idle-bursts/bursts.nv).

Place the binaries in timing/nervous, counts/nervous and ref/nervous beside the two saved modules. Generate timing.orders and counts.orders by redirecting `python3 orders.py timing` and `python3 orders.py counts`. Generate ref.orders with `python3 pairs.py`. Copy those files and the rc drivers into the measurement directory. Run `rc measure.rc timing`, `rc measure.rc counts` and `rc repeat.rc` sequentially. The positive control uses `nvwakesteal=sender counts/nervous -p 4 -s -X burst.nvb run 500`. [Five-mode driver](measure.rc) · [Block orders](orders.py) · [Two-mode driver](repeat.rc) · [Pair orders](pairs.py)

Unpack [the guest samples](samples.tgz) into an empty directory, then run [analyze.py](analyze.py) with that directory as its argument. It validates the logs and writes per-run timings and diagnostic counts to runs.tsv. The archive includes the original 24 pairs for comparison.
