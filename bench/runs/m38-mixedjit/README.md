# M38 mixed ARM64 JIT workloads on limb

The [shared arena](../m38-arena/README.md) helped when more than five
blocks were useful in a single Nervous VM. The largest change was in
a process running both Forest solvers. The earlier solver used all
five available segments and the later one ran mostly interpreted.
With the arena both orders took about 5.7 ms. Workloads already
fitting in five segments saw little change.

## Matched measurements

Warm elapsed times in ms, median of per-process means. Gains use the
median of paired old time / arena time ratios. Counts are final
published loop + AVL sites. See the [summary](summary) for cold
results, quartiles and pair counts.

| Workload | Old | Arena | Throughput change | Sites old to arena |
| --- | ---: | ---: | ---: | --- |
| Forest 1 then 2, one grid | 133.447 | 5.676 | 23.50x | 5+0 to 8+0 |
| Forest 2 then 1, one grid | 16.466 | 5.731 | 2.85x | 5+0 to 8+0 |
| Raster runs and AVL histogram | 3.743 | 2.617 | +43.73% | 5+0 to 6+1 |
| Raster runs alone | 0.519 | 0.472 | +8.69% | 5+0 to 6+0 |
| Hill Climbing 64x64 | 35.269 | 35.173 | +0.12% | 4+1 |
| Obscured Airfield 1 | 40.797 | 40.743 | +0.25% | 4+1 |
| Obscured Airfield 2 | 92.226 | 92.287 | -0.09% | 3+1 |
| Soft Serve 1 | 473.786 | 473.943 | +0.15% | 3+1 |
| Soft Serve 2 | 815.452 | 816.875 | -0.16% | 2+1 |
| Forest 1 alone | 0.474 | 0.463 | +1.40% | 5+0 |
| Forest 2 alone | 5.451 | 5.419 | +0.38% | 5+0 |
| through_fair | 0.0494 | 0.0500 | -1.45% | 3+0 |

The shortest control won 7/16 pairs. In a separate 64-pair repeat
with 31 warm runs per process it went from 47.04 to 46.78 us
(+0.60%, 40 wins, middle half -0.57 to +1.98%). The initial
slowdown did not reproduce. Both storage modes ran identical native
work on each control that fit. Airfield 1 published another loop site
in trial 3 on both sides. One warm Airfield 1 control collected 102
times instead of 103. All timings include collections.

## Why the change varies

* [Combined Forest](both.inc) runs the existing scan and forest
  functions in either order against a single grid and returns
  both answers (327, 1242). With scan first, warm native work rose
  from 1,732,936 to 35,499,939 of 35,541,863 reductions. Collections
  fell from 143 to nine. This extreme ratio describes previously
  starved code. Each part alone already fit within five blocks.
* [Raster histogram](hist.inc) groups spans by starting column,
  sums their lengths in an intmap, then looks the totals up again
  to compute a weighted score. The encoder filled the original five
  slots before AVL could publish. The arena ran six loop sites plus
  an AVL site with 12,101 warm descents. It won all 16 warm pairs.
  Cold throughput rose 29.60%. The encoder alone won 15/16 warm
  pairs, with only a 2.91% median gain cold.
* A second executable used the same arena on both sides and
  deliberately refused a sixth live block on the control side.
  Removing that cap reproduced 24.06x and 2.93x for combined
  Forest, +41.34% for the histogram and +6.40% for encoding alone.
  This isolates capacity from changes to segment placement.
* Hill, Airfield and Soft Serve ran both backends even with the old
  storage. Soft Serve 2 retained 6,375,306 warm descents per job on
  both sides. Matching site counts and native work explain why the
  earlier shuffled-search gain cannot be applied to every program.

## Safety checks

The clean arena build passed mk jit-check including 4,480 nested
grants with moving GC. Separate stock and arena executables matched
the interpreter on each job. Every timed trial compared its answer
and reduction count with the interpreter, checked pause/resume
balance and required zero failed collections. The host analysis also
reconstructs the raster checksums independently.

[Lifetime checks](saved/life) ran Hill, Airfield 1 and the histogram
in both release orders. Trial 0 ran both backends and stopped one.
Trial 1 reran the same job using the survivor's native code. Trial 2
restarted the missing backend, ran both and stopped both. Trial 3
rebuilt from an empty arena and detached again. Live counts matched
published sites, partial release kept the allocation intact, and
final release cleared the mapping, offset and count. All 24 jobs
collected and retained the expected answer and reductions. Mode 12
releases loop code first and 13 releases AVL first.

This is a single-scheduler ARM64 prototype. Hole reuse, simultaneous
publication by multiple schedulers and a production change are
outside this study. See the [integration checks](../../../milestones/38-native-execution.md#shared-arm64-code-arena).

## Reproduction

From the Nervous checkout on limb with git/fs mounted and the same local input, input6
and input9 files (hashes only in this archive), run

    rc bench/runs/m38-mixedjit/run.rc /tmp/nervous-mixedjit-check

Transfer its saved directory to a host and run
`python3 report.py path/to/saved` here. Run `python3 report.py`
for the archived recording. Setup restores the pre-arena ARM64 backend
from commit 8988b9e7 in the scratch copy before applying the prototype
patch. The remaining runtime comes from the checkout. The recording
used the M38 collector. Compare saved/hashes when repeating the run.
The other dependencies are the
M37 timer and mixed mask, and the Hill fixture generator. Both JITs
are requested, with one scheduler, ordinary GC, default linking and
the unchanged 1,000-reduction quantum. Saved bytecode is fixed within
each comparison.

The timer brackets nvmachinerun with barriered ARM64 counter reads.
Cold means the first job with empty code caches. It includes JIT
compilation and input processing. Each later job has a fresh scheduler
and actor heap but retains JIT sites. Process startup, module loading
and reporting are outside this interval. Each pair uses the same
executable, selecting storage before the first job. ABBA ordering
balances which side runs first.

* saved/times has 16 pairs per job, with one cold and seven warm
  runs for shorter jobs, three warm for Hill and Airfield and one
  warm for each Soft Serve part. saved/pairs has ten pairs per
  combined Forest order, two warm runs each. saved/limit repeats
  seven workloads with 12 pairs and the five-block control.
  saved/tiny holds the extra through_fair repeat.
* Columns are job, pair, storage (0 control, 1 full arena), trial,
  frequency, ticks, reductions, collections, dispatches, loop sites,
  batches, loop reductions, pauses, resumes, AVL sites and descents.
  The Python report checks trial counts, work consistency and the
  lifetime records. The runner compares the actual outputs on limb.
