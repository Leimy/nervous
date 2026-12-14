# M37 | Cost of discarded native calls on limb

Keep the bounded replay policy for Forest. Skipping all 485 discarded
attempts saved **6.69 us** per warm search in a paired diagnostic,
roughly **1.4%** of measured execution. The runnable peer got CPU time
sooner with nested calls than with leaf calls alone. There is little
evidence here for paying to save a partial native child on every exit.

## Where the work goes

The [nested prototype](../m37-nested/README.md) completed 1,255 direct
calls and abandoned 485 in warm Forest Part One, on one ARM64 scheduler.
425 of the discards yielded at an earlier completed parent backedge.
46 hit the child budget without earlier progress. The other 14 finished
the child but failed to commit the caller's continuation. These last
two groups take the normal pre-call path. The uncommitted child work
totalled 1,044,969 eighth-reduction units, or 130,621 reduction
equivalents. This counts completed native checkpoints and omits work
inside a partially executed iteration. Reduction equivalents measure
VM work, not elapsed time. Forest still returned 327 and charged
1,748,415 reductions in every run.

The [diagnostic patch](measure.patch) records the last failed attempt
in each generated caller invocation using one warm execution. It then
alternates ordinary execution with a run that skips that child call
and goes directly to the recorded exit. Both paths pay for the same
lookup. The driver rejects any change to the sequence of grants, returned
fuel, attempts, commits, resume markers or remaining allocation space.
The skip count must match every recorded miss. The shortcut requires
advance knowledge and belongs only in this fixed-input experiment.

This estimates the time spent doing speculative work that will be
discarded. Both runs still pay for argument staging, the retry and the
useful final execution. A real continuation would have different costs.

| Warm solo Forest | Paired saving in us | Faster pairs |
|---|---:|---:|
| First | 4.67 | 91/144 |
| Second | 7.42 | 102/144 |
| Third | 6.21 | 87/144 |
| Pooled | 6.69 | 280/432 |

The pooled median of paired differences had a 95% bootstrap interval
of 4.23 to 8.85 us, resampling whole launcher rounds. The interquartile
range across pairs was -7.29 to 22.97 us. Use the paired estimate for
this small effect. The median instrumented ordinary time was 473.75 us.
Without the diagnostic emitter it was 456.89 us. Assigning the same
pair labels to identical runs in the latter build produced median
differences of 1.00, -0.06 and -0.31 us in three series.

## A second runnable actor

[The race fixture](peer.inc) reads the same grid, spawns a CPU-bound
actor immediately before scanning, and runs the same search. The peer
has enough work to outlive the scan. Spawning shifts the grant boundaries
slightly to 1,256 commits and 486 misses. Both variants completed in
4,148,429 reductions including the peer. The checked interval begins
just after the peer is requeued and ends just before its next dispatch.
Include intervals containing one intervening root dispatch, including
GC. Exclude initial launch, input and the period after the root finishes.
This is ready-queue wait on one scheduler. It does not measure mailbox,
network or timer latency.

### Scheduler timing with the original emitter

The [control build](plain.rc) removes the recording and skipping logic
and retains scheduler timestamps and counters. Tick resolution was
approximately 41.7 ns. Values below are pooled nearest-rank quantiles.

| Mode | Intervals | p50 | p95 | p99 | p99.9 |
|---|---:|---:|---:|---:|---:|
| Direct leaf calls | 1,442,880 | 250 ns | 625 ns | 875 ns | 2,042 ns |
| Nested grid calls | 1,547,424 | 125 ns | 208 ns | 292 ns | 875 ns |

Both p95 and p99 improved in all 864 matched warm runs. In each of
three series nested p95 and p99 were 5 and 7 ticks. The leaf comparison
was 15 and 21-22 ticks. The maximum waits were 38.7 us for leaf and
37.2 us for nested, so the percentiles are not a bound.

### Isolating replay

With the diagnostic emitter, skipping the 486 discards reduced the
mean of affected waits by 14.39 ns (95% round bootstrap 13.11 to
15.68 ns). This is an average across 209,952 intervals per condition,
below the clock resolution for a single observation. Intervals without
a discard or collection changed by 0.11 ns (-0.85 to 1.04 ns).
The affected waits sum to approximately 7 us saved per scan. Across
all peer waits p95 went from 6 to 5 ticks and p99 from 12 to 13 ticks.
There is no clear p99 benefit from removing replay. The recording
itself changes timing, so use the control table for scheduler latency.

The paired median saving for the entire two-actor job was 3.85 us
(-0.27 to 8.87 us). That elapsed-time comparison alone is inconclusive.
The stronger result is that the original nested path reduces peer
wait despite the extra dispatches.

## Reproduction

From the project root on the fixed ARM64 guest with the private input
used by the [nested experiment](../m37-nested/README.md), run

```rc
mk
d=/tmp/nervous-m37-replay-$pid
rc bench/runs/m37-replay/run.rc $d
```

The [driver](run.rc) copies the sources, layers the scratch patches
and uses the M37 scheduler timer. Original Forest bytecode SHA1 is
`2c5782d1f13b9c440d8a51ca7253803d3863faa4`, and the race bytecode is
`e1fbbf223c1d18cfc826a936e6b72eabee372375`. Each [series](series.rc)
rotates the six job orders. Discard round zero, the cold run and the
training run. Each remaining round has six adjacent, order-balanced
pairs with fresh actors and a warm JIT. All measured pairs are included.

Run `python3 report.py` beside [samples](samples) to validate the six
series and regenerate the statistics. To analyze a rerun copy its six
result directories under a fresh samples directory beside the script.
First, second and third use the diagnostic emitter. Control, repeat
and extra use the original emitter.

- time.tsv records round, job, trial, Hz, ticks, reductions, collections,
  dispatches, skip flag, caller events, direct nested commits, misses,
  skips, discarded work units, early yields, short children without
  progress, ordinary misses, returned-but-uncommitted children, pauses,
  resumes, native reductions and batches. Diagnostic fields are zero
  in the controls.
- wait.tsv records round, job, trial, classification, ticks and frequency.
  Bit 0 marks a discarded attempt, bit 1 a collection. Timings are
  buffered and histogrammed after the run. Outliers are retained.
