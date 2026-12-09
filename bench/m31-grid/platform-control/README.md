# Foggy Forest and the arm64 platform control, 2026-12-07

The limb checkout was at `4ba458d`. The current Foggy Forest example uses proper lists. The search began with the same 141×141 flat grid in memory on both systems. Every timed search returned 1,242. The same-Mac arm64 macOS guest comparison remains open. All OTP results here are native macOS.

## CPU-only control

The native Mac and limb ran the same 40 instruction bytes, checked in both linked executables. The leaf function sums squared indices modulo seven over 14 million iterations and returns 28 million. Each sample first checks four warmup calls. Both timers bracket the fifth call, excluding launch, bridge and printing. The 24 measured pairs had balanced randomized order and ran sequentially. The Mac median was 7.283 ms and the limb median was 7.592 ms. The median of the within-pair limb/Mac ratios was 1.0054. Limb won 11 pairs. A descriptive 95% bootstrap interval for the median paired time change was −7.0% to +12.6% (4,000 resamples of whole pairs). The loop makes no system calls and has no actor handoff or data-memory loads. Its timings characterize this compute workload and these power and scheduling conditions.

Build the Mac driver with `cc -O2 -o mac mac.c count.S`. In a fresh guest scratch directory named `cpu` run `7a count.s && 7c limb.c && 7l -o cpu limb.7 count.7`. Run `python3 measure.py /absolute/path/to/vzrun /guest/parent/of/cpu` in the Mac directory containing the executable. Raw rows in `cpu/trials` are block, platform, nanoseconds and sum. Discard block zero.

## Native OTP controls

The arm64 Mac ran OTP 29.1.2, ERTS 17.1.1 JIT, on macOS 27.2.1. Prime-count took 29.203 ms and parity took 1.584 ms (one online scheduler, 24 measured blocks). Prepared Foggy Forest took 7.183 ms (one scheduler, 16 blocks). Eight rings with four online schedulers, 40 ms idle periods and 40,000 hops per burst achieved 1.612 million active hops/s. Median first-handler latency was 9.83 µs and per-worker send-to-handler p95 was 34.46 µs. The smaller 1,600-hop burst measured 0.918 million active hops/s and 29.38 µs per-worker p95.

Use the existing [native forest runner](../erlang/native_runner.erl), [arithmetic runner](../../runs/register-calls/reentry/frame_bench.erl) and [burst driver](../../runs/erlang-bursts/run.py). Forest and parity raw times are ns and µs respectively. Burst rows in the compressed TSV include warmups. The [burst summarizer](../../runs/erlang-bursts/summary.py) takes 12 measured bursts per size in each of 20 blocks.

## What to optimize in the forest search

All limb variants used the same executor, flat grid, tree pair order and tile probes. The executable SHA-1 was `71c9f4e36e02f41a96ece6ccb83d3068e2962459`.

| 24 balanced blocks | Median ms | Median paired saving vs stock | Collections |
|---|---:|---:|---:|
| Current solver | 286.13 | — | 312 |
| Pass known height into the inner loop | 274.01 | 4.03% | 270 |
| Pattern-match the tagged corner result | 285.25 | 0.30% | 256 |
| Both changes | 273.47 | 4.16% | 213 |

A separate 18-block comparison kept the height change and varied the producer of the corner result. The specialized helpers check coordinate types, bounds and binary storage and use the original grid API as a fallback.

| 18 balanced blocks | Median ms | Median paired saving vs height | Collections |
|---|---:|---:|---:|
| Height plus ordinary grid lookup | 273.35 | — | 270 |
| Flat helper returning the tagged byte | 267.89 | 2.06% | 213 |
| Same flat helper returning the tree predicate directly | 245.34 | 10.27% | 97 |

The predicate won all 18 blocks against the ordinary lookup. These measures include call, comparison, allocation and collection effects together. The stock and predicate medians are about 39.8× and 34.2× their common native OTP reference, respectively. This was a source-level experiment. A checked grid predicate is a candidate for an API or compiler optimization. Its benefit across multiple callers and row-map grids still needs measurement.

For reproduction use the timer-building part of [setup.rc](../erlang/setup.rc), stopping before its stage-generation loop, in a fresh scratch directory. Supply the original flattened private grid as `forest.bin` (SHA-1 `63b166a468a6e5e482001369f24481dc02ac20f3`). Run `python3 generate.py /path/to/examples/foggy_forest.nv`, then `python3 probe.py`, in scratch. Append `fn prepared(grid) { forest(grid, 141, 141, 0, 0, [], 0) }` to each generated .nv file, then compile each with `nervous -L /path/to/lib -c` to the same basename with .nvb. Run `rc measure.rc` and `rc probe.rc` there. Raw guest rows contain block, variant, elapsed ns, reductions, collections and answer. Block zero is warmup. Every four-way order ran once in the first series, and every three-way order ran three times in the second.
