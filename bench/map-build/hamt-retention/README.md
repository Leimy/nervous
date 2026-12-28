# Historical map versions in one long-lived actor

The experimental hash array mapped trie (HAMT) makes a good candidate for
an opt-in unordered map alongside ordered AVL maps. Across ordinary
4,096-key workloads it retained fewer live words and completed the same
updates faster. It sometimes spent more total time collecting because the
runtime gave it a smaller heap. Deliberate full-hash collisions reverse
the memory advantage. Keep the public ordered map API and the current
collector policy while evaluating integration.

The recorded timings include separate JIT changes for AVL rebuilds,
tuple construction and term comparisons. These affect the AVL control.

This lab depends on the [isolated HAMT experiment](../hamt/README.md).
All instrumentation and heap controls apply only to disposable copies.

## Live heap and time

The same saved images ran with one scheduler on limb (9front ARM64,
7c under 9vz) and macOS (Apple Silicon, Clang). Live heap, capacity,
collection counts and reductions agreed across hosts. The table gives
**AVL / HAMT** in that order. History excludes the current version.
Each GC time is the median total over 32,768 updates in milliseconds.

| Keys | Prior versions | Writes apart | Live KiB | Capacity MiB | GCs | limb GC ms | Mac GC ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Spread | 0 | 1 | 224 / 175 | 0.5 / 0.5 | 75 / 47 | 6.39 / 3.80 | 4.04 / 2.00 |
| Spread | 16 | 1 | 235 / 183 | 0.5 / 0.5 | 101 / 68 | 9.28 / 6.01 | 5.92 / 3.16 |
| Spread | 256 | 1 | 391 / 298 | 1 / 1 | 44 / 30 | 7.68 / 5.08 | 4.74 / 2.63 |
| Spread | 16 | 64 | 563 / 363 | 2 / 1 | 14 / 24 | 4.00 / 5.25 | 2.44 / 2.70 |
| Spread | 64 | 64 | 1,579 / 921 | 4 / 2 | 8 / 14 | 7.30 / 8.21 | 4.09 / 4.13 |
| Spread | 16 | 256 | 1,100 / 697 | 4 / 2 | 8 / 12 | 5.49 / 5.13 | 2.95 / 2.54 |
| Dense | 16 | 64 | 554 / 353 | 2 / 1 | 14 / 24 | 3.61 / 4.29 | 2.11 / 1.98 |
| Mixed | 16 | 64 | 588 / 401 | 2 / 1 | 14 / 27 | 4.06 / 5.29 | 2.31 / 2.49 |
| Common prefix | 16 | 64 | 1,162 / 973 | 4 / 2 | 21 / 52 | 7.64 / 15.66 | 4.04 / 8.57 |
| Full collisions | 16 | 64 | 554 / 559 | 2 / 2 | 14 / 17 | 3.54 / 4.60 | 2.14 / 2.56 |

See [all default cases](summary.tsv) for stack, allocation, peak occupancy,
GC copy volume, longest observed collection per trial and wall times.

- At 64 prior spread-key versions, sharing saved 42% of live space versus
  AVL. The actor allocated 493 versus 672 bytes per write including the
  staging and history code. The 32,768 writes took 19.23 versus 34.62 ms
  on limb and 10.04 versus 20.53 ms on macOS. Despite the extra collections,
  the median longest collection on limb was 0.68 versus 1.04 ms.
- With spread keys the HAMT used less space for 256 consecutive prior
  versions than for 16 versions separated by 64 writes. The amount changed
  between retained roots matters.
- After releasing history in the 64-version case, live space returned to
  175 KiB for HAMT and 224 KiB for AVL. Releasing the current map left
  two harness words in every trial. The actor still owned its high-water
  capacity. The collector never shrinks an existing contiguous space.
- All 4,096 deliberately colliding keys route to the same AVL collision
  tree inside the HAMT. For just the current version, HAMT used 256 KiB
  versus 224 KiB for AVL and reserved twice as much. With 16 historical
  roots limb took 37.05 ms versus 31.66 ms. The Mac took 16.38 versus
  20.00 ms. This case is a stress bound on the tested keys.

## Equal-capacity control

The collector grows in powers of two to keep at least half its space
free when sizing a copy. The smaller live set can leave less room between
collections. For a separate [control](control.tsv), compact both actors
and grant exactly 4 MiB to each just before timing. The snapshots and
reductions matched the default runs.

| Keys and history | AVL / HAMT GCs | limb GC ms | Mac GC ms | limb wall ms | Mac wall ms |
|---|---:|---:|---:|---:|---:|
| Spread, 64 every 64 | 8 / 4 | 6.67 / 2.86 | 4.02 / 1.26 | 33.74 / 13.61 | 20.53 / 7.09 |
| Prefix, 16 every 64 | 20 / 17 | 7.23 / 5.96 | 3.93 / 3.15 | 90.99 / 46.84 | 39.00 / 23.19 |

For the prefix HAMT the default 2 MiB heap copied 49.8 MiB in aggregate.
At 4 MiB it copied 16.3 MiB. Both controls also start freshly compacted.
This is evidence of a space/time tradeoff. A 4 MiB floor per actor
would be expensive and some individual collections can take longer.

## Method and limits

[retain.nv](retain.nv) builds 4,096 zero-valued keys. The actor replaces
each key once per 4,096 writes, in the same permuted order for both
implementations. It saves previous roots in a bounded FIFO. After 8,192
warm-up writes it measures 32,768 more writes. Every saved map is checked
after a moving collection by size, oldest and newest values and a full
fold against the expected arithmetic series. The current version is
checked again after releasing the queue. Only the import and map calls
change between the two source files.

Dense keys are consecutive integers. Spread keys are multiplied by
2654435761 modulo 2^32. Mixed keys alternate integers and tagged tuples.
Binary keys share the first 128 bytes and vary in the final four bytes.
The collision test uses the same integer construction as the HAMT lab.

The private [probe](retain.h) times demand collections around
nvexeccollect using fastticks, including root setup, copying and release.
Wall time includes demand GC and benchmark bookkeeping. The probe
counts contiguous heap bumps between collections and samples occupancy
at collection boundaries. Three explicit collections after the timed
interval measure live roots with history, current only and after release.
The [control patch](equal.diff) adds two untimed collections before timing.
The probe reserves eprint markers in this one-actor executable. Use
only the matching benchmark. GC offload and stress are disabled. The
normal 1,000-reduction quantum and JIT are enabled.

Live heap includes keys, values, map nodes, FIFO and reachable benchmark
terms. Capacity is the managed actor space. The stack is shown separately.
These are logical heap measurements. Process RSS, allocator overhead,
transient collector buffers, machine code and simultaneous actors are
outside the measurement. This workload keeps snapshots local. It does
not measure sending entire maps or persisting them over the network.

Eight rounds reverse platform and implementation order. Each case runs
four fresh actors per round. The first actor includes cold compilation.
Medians use the other 24 trials. All 1,792 default and 256 control results
were checked, including matching memory and accounting counters for each
cold or warm configuration across hosts. The 28 default cases were also
checked in the Mac interpreter. The limb smoke test compares answers
from the uninstrumented executor and both instrumented variants.

## Reproduce

From the project root on limb, run the isolated checks and smoke test.

```rc
rc bench/map-build/hamt-retention/run.rc
```

On macOS, use the same directory contents and prerequisites as the HAMT
lab, including 9vz, Plan9port, the hosted patches and Python 3. Run from
this directory with a fresh destination. The wrapper builds both private
executors, transfers saved images, checks their digests and removes
the temporary guest build.

```sh
sh run.sh /private/tmp/nervous-map-retention
```

The Mac record includes both sets of trial logs. Recompute and verify
the summaries without rerunning the VMs from that directory.

```sh
python3 sample.py --verify paired
python3 sample.py --verify control --equal
```

Before general release, settle the unordered API, equality and serialization
rules, verify the portable path and JIT fallback on AMD64, and exercise
large-key work limits, peer latency and message copying in a service.
