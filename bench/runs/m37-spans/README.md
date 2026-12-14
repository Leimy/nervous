# M37 | Horizontal run-length encoding on limb

The unchanged [nested-call prototype](../m37-nested/README.md) benefits
a second caller. On a mixed raster it saved **12% warm and 8% cold**.
Four-pixel runs were 2.15x faster warm. No direct call completed on
uniform runs of 32 pixels or longer. The results support using this
path for short helpers that generally fit within one scheduler slice.

## Workload

The [encoder](spans.nv) scans a monochrome raster. At each foreground
pixel the caller invokes a helper to find the first pixel past the run,
then prepends a (row, column, length) tuple to a list and advances to
that position. A second pass computes a checksum from every span.
This exercises a different caller, child, traversal and allocation pattern
from Forest. It intentionally uses the same supported shape of checked
grid access and a call followed by construction and recurrence. These
results do not establish a gain for arbitrary nested calls.

All [generated inputs](masks.rc) are 256 by 96 with 12,288 lit pixels.
Adjacent rows are complements. Uniform masks alternate foreground and
background at the specified run length. The mixed mask uses a fixed
sequence of lengths from 1 to 24 clipped at the row boundary. It has
1,000 foreground spans.

## Measurements

Median microseconds over two series of 48 matched rounds on ARM64
with one scheduler. Both modes use the same executable and saved
bytecode, with the leaf optimization enabled. Only `nervous_nested`
changes. The warm counters below are for the enabled case.

| Pixels per run | Cold off | Cold on | Warm off | Warm on | Warm saving | Direct commits | Discards |
|---|---:|---:|---:|---:|---:|---:|---:|
| Mixed | 897.93 | 826.08 | 620.00 | 545.81 | 12.0% | 689 | 935 |
| 1 | 4029.86 | 2224.32 | 3642.14 | 1917.41 | 47.4% | 12,282 | 48 |
| 4 | 1574.26 | 871.37 | 1301.02 | 603.88 | 53.6% | 3,068 | 667 |
| 8 | 998.87 | 698.08 | 733.03 | 453.46 | 38.1% | 1,488 | 46 |
| 16 | 801.83 | 682.27 | 538.25 | 430.61 | 20.0% | 765 | 49 |
| 32 | 766.35 | 754.41 | 502.82 | 448.14 | 10.9% | 0 | 765 |
| 64 | 689.96 | 666.12 | 418.19 | 410.39 | 1.9% | 0 | 381 |
| 128 | 663.02 | 659.85 | 400.09 | 395.30 | 1.2% | 0 | 190 |

The mixed and 1 through 16 pixel masks won all 96 warm comparisons
each. On mixed input the paired saving was 73.36 us (95% bootstrap
interval 67.99 to 83.08 us). Both modes collected ten times. Four-pixel
runs saved 694.86 us paired and collections fell from 12 to 11.
An initial six-mask study gave 12.1% and 53.4% warm savings for mixed
and four-pixel runs. The table reports the subsequent clean build with
all eight masks.

The 32-pixel case is a useful warning. A child attempt is bounded by
the remaining grant and the 1,000-reduction cap. A miss can yield and
retry before resuming through the ordinary VM frame, so several
attempts may correspond to one span. With 32-pixel runs the switch
changed scheduling and warm collections fell from ten to nine. The
warm improvement cannot be attributed to successful direct returns.
At 64 and 128 pixels both modes collected nine times. None of the
three long-run masks had a clear cold benefit in the paired intervals.

## Correctness and fairness

- The [reference](reference.rc) independently computed span checksums
  with awk. Every timed answer and reduction count matched the stock
  executor. The Python report also regenerates the masks, counts spans
  with a regular expression and checks the answers.
- The regular JIT suite passed 221,648 boundaries. The [new driver](check.rc)
  reuses the [M37 grant oracle](../m37-nested/nested.inc) on the
  [encoder fixtures](probe.inc), extending the sweep through 1,280
  reductions at all eight fractional offsets. All 10,240 trials agreed
  on live state before and after moving GC and on the full result list
  and reductions after resumption. 3,958 trials linked before collection.
  The frame limit, truncated grid and long child agreed with the interpreter.
- The interleaved checks recorded 104 overlapping pauses, 310 moving
  collections and 105 single-step retries. Three ordinary one-reduction
  carries matched the same interpreter grants. A spawned peer replied
  before the zero-timeout receive. Off, on, GC stress and two schedulers
  all returned 348060 in 38,116 reductions. Enabled single-scheduler
  execution made 92 direct calls and collected 15 times. Stress forced
  3,369 collections. Stress and multiple schedulers bypassed linking.

## Reproduce

From the project root on fixed ARM64 9front, use a fresh directory.

```rc
d=/tmp/nervous-m37-spans-$pid
rc bench/runs/m37-spans/run.rc $d
```

The [driver](run.rc) builds in scratch using the existing direct and
nested patches. The patched loopjit.c SHA1 was
`4113b6a1be4f345b58eb7939bb4c6c06210fa4c3` and spans.nvb was
`0850115c575f7d3d74b5cfc0e967a0f68722942f`.
The [timing loop](series.rc) alternates mode order, job order and
cache reset position. It measures scheduler execution including input,
encoding, checksum and GC. It excludes launch and module loading.
Each process runs cold, with a cache reset, and twice warm with fresh
actors. The two warm times are averaged per round. Round zero is
discarded. The standard launcher starts cold.

Run `python3 report.py` beside [samples/limb.tsv](samples/limb.tsv)
and [samples/repeat.tsv](samples/repeat.tsv). A rerun produces these
files in the chosen scratch directory. Each row starts with round,
mask, nested flag, reset index and verified answer. The remaining
columns follow the [nested timer format](../m37-nested/README.md)
starting at run index.
