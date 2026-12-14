# M37 | Cold and warm JIT costs on limb

The largest measured warm cost shared by both programs is the work around
calls and transfers between the executor and generated code. The short
call benchmark also spends about 29% of warm time collecting. Speeding up
constructor stores alone offers little headroom.

## Timings

Medians in microseconds from 40 rounds of the [paired series](paired.tsv).
Each round used a cold run, a forced JIT reset and two runs with published
code. The two warm times are averaged within each round. Each run starts
with a fresh scheduler, actors and heaps. Forest rereads the same file.

| Scope | Calls cold | Calls reset | Calls warm | Forest cold | Forest reset | Forest warm |
|---|---:|---:|---:|---:|---:|---:|
| Whole VM run, no internal timing | 309.2 | 232.5 | 150.4 | 968.6 | 863.6 | 642.1 |
| JIT compilation including publication | 53.2 | 30.4 | 0 | 99.1 | 76.9 | 0 |
| Of which encoding and publication | 8.1 | 7.6 | 0 | 19.3 | 19.2 | 0 |
| Call setup and frame returns | 39.9 | 28.3 | 26.7 | 90.7 | 77.4 | 64.6 |
| JIT entry and exit estimate across all loops | 39.0 | 37.0 | 33.5 | 130.1 | 123.9 | 117.7 |
| Tuple, list and binary construction estimate | 4.1 | 3.5 | 1.3 | 24.6 | 24.4 | 14.2 |
| Moving collection | 68.1 | 61.0 | 43.5 | 63.6 | 53.2 | 42.9 |

The columns are independent medians from separate builds. The rows do
not form an exhaustive accounting. The untimed remainder includes general
dispatch, scheduling, device I/O and generated computation. Publication is
a subset of compilation. Native construction is part of generated execution.
Probe overhead and differences between runs limit precision.

- **Cold** starts the first VM run in a process after loading verified
  bytecode and spawning the root. The timer brackets `nvmachinerun`.
- **Reset** frees generated code and clears hotness counters in the same
  process before repeating. Half the rounds reset on the second run, half
  on the third. Destroying and initializing the JIT is outside the timer.
- **Warm** reuses the module, generated code and site decisions. No new
  compilation was observed. The normal launcher does not persist this cache
  across invocations.

Warm beat cold and reset in all 40 measured rounds for each program.
Median paired savings from reset to warm were 82 us for calls and 218 us
for Forest. Only 30 and 77 us respectively were spent compiling on reset.
Reused sites can run natively from their first call. The cold-to-warm
difference also includes first-use effects unrelated to the code cache.

## How strong is the evidence?

The [interleaved M36 control](paired-stock.tsv) with just the previous
nsec timer took 300 and 964 us. The profile driver's first run took 309
and 969 us. These agree closely with the separate control experiment
(295 and 960 us). Earlier pilot series with different launch schedules
ran much slower on limb, around 694 and 2364 us for the first run. Even
the M36 binary slowed in a shared-log pilot. The cause was not isolated.
Use the interleaved comparisons for attribution. Do not extrapolate these
absolute times to other hosts or infer an Erlang gap from a warm rerun.

The C probes read the ARM64 virtual counter with instruction barriers.
We checked its rate against elapsed time and used the guest fastticks
frequency (about 24 MHz). Whole runs use a single pair of cycles reads.
For each C scope the report subtracts the measured cost of an empty
timestamp pair averaged over 10,000 reads per invocation. Individual
events can be shorter than a tick. Totals over many events are estimates.

Timing every frame, wrapper or leaf in separate builds added up to 45%
to warm call time and 27% to warm Forest time. A [second series](sparse.tsv)
rotated the probes over one in eight events, scaling by eight. It reduced
those overheads to about 8% and 6% or less. The interleaved
[stock medians](sparse-stock.tsv) were 301 and 996 us.

| Warm estimates, us | Calls all | Calls sampled | Forest all | Forest sampled |
|---|---:|---:|---:|---:|
| Wall without internal timing | 150 | 150 | 642 | 652 |
| Frame setup and returns | 27 | 30 | 65 | 70 |
| JIT entry and exit | 33 | 35 | 118 | 121 |
| Combined, median of per-round sums | 60 | 64 | 181 | 193 |
| Construction | 1.3 | 1.5 | 14 | 13 |
| Collection | 43 | 45 | 43 | 45 |

Sampling cannot reliably subtract infrequent nested compilations from
cold enclosing intervals. The sparse cross-check uses warm timings for
those scopes. Collection, compiler and generated construction probes keep
their original sampling rates.

## Independent replay

Running the full driver again reproduced the counters and the ordering
of costs but at substantially different absolute speeds. The replay's
interleaved M36 controls also slowed to 462 and 1,932 us. The first-run
harness had a wider spread, particularly on calls. These are separate
series, not pooled. The source of this variability is unknown.

| Replay, us | Calls cold | Calls warm | Forest cold | Forest warm |
|---|---:|---:|---:|---:|
| Wall | 728 | 376 | 2264 | 1500 |
| Compilation | 123 | 0 | 194 | 0 |
| Frame setup and returns | 124 | 92 | 236 | 144 |
| JIT entry and exit | 109 | 94 | 285 | 240 |
| Construction | 8 | 3 | 62 | 33 |
| Collection | 188 | 114 | 133 | 77 |

In this replay, combined transition estimates were 187 and 369 us warm.
The sampled check found 185 and 392 us. Warm still beat cold for both
programs in 39 of 40 rounds each. See the [second series](repeat/paired.tsv)
and [sampled replay](repeat/sparse.tsv). Pass `repeat` as the second
argument after `paired` or `sparse` to report.py.

## Boundaries

- Compilation covers loop and continuation compilation attempts plus
  call-chain analysis, including failed attempts. The publication subspan
  covers encoding, segment attachment, copying and flushing executable code.
- Frame timing starts at call preparation, includes the eligible-chain
  check, push or replacement, argument movement and entry lookup. It ends
  before entering the compiled loop. Returns cover popping and forwarding
  the result up to the continuation. Root completion and general dispatch
  are excluded. No inlined call chains ran. The report subtracts the chain
  compilation span. Warm pushes dominate returns in both tests.
- JIT entry and exit is the measured time in `nvlooprun` and
  `nvloopafter` less compilation and separately measured leaf time.
  This includes guards, staging registers, exits, work accounting and
  backedges across all loops. Only some of it is specific to calls.
- Construction times interpreter tuple/list builders and the binary
  slice, remainder and join paths including payload copies. Native timing
  begins with the output cursor load and ends after its commit, including
  intervening instructions. It subtracts a generated empty bracket.
  This covers successful groups of constructors and reconstructed call
  tuples. It excludes space checks, most setup, other runtime allocations
  and collection. The calls estimate is small compared with timer overhead.
- GC spans `nvexeccollect` from root enumeration through cleanup including
  heap growth. The call benchmark has four scheduler collections and the spawned peer's
  initial compaction. Forest has ten collections. Initial root compaction
  precedes the timed region.

## Acceptance and next experiment

The programs returned 64 (including a peer reply before the zero-time
receive) and 327. Total reductions held at 78,064 and 1,748,415 across
all variants. Pauses equaled resumes. Calls used two published sites and
71,654 cold or 73,376 warm native reductions. Forest used five and
1,711,726 cold or 1,721,014 warm. Both series included one discarded round.

Start with the call to `sum_rows` in `through_fair`. Measure a guarded
fast path for an already compiled callee and its return into a compiled
continuation. Preserve ordinary frames at every possible exit and compare
reduction grants, forced collections and peer progress. Check Forest for
transfer. The entire transition estimate is not recoverable by removing
one call boundary.

## Reproduction

Use a fixed ARM64 kernel as specified in the [JIT guide](../../../tools/jit/README.md).
The [driver](run.rc) assumes the project root, an existing stock launcher,
and the private Forest map named `input`. The [profiling patch](profile.patch)
applies only in the disposable tree created by the driver. Use revision
`91bf7678942fe2c90970173d6d109de7cbe17764` for the runtime sources.
The suite of probes is specific to these fixtures with one scheduler,
the loop JIT enabled, AVL off and normal inline GC.

```rc
mk
d=/tmp/nervous-m37-$pid
rc bench/runs/m37-profile/run.rc $d
```

The original input SHA1 is `175c67530eaec99dc01a07505d768d4e6a7bfb01`.
The saved loops and Forest modules had SHA1s
`72904c304fcee8cef9a01c06b0f4530228c7f177` and
`2c5782d1f13b9c440d8a51ca7253803d3863faa4`. On a host with Python 3
run `python3 report.py` and `python3 report.py sparse` beside the four
tables to check counters and print medians and interquartile ranges.

The space-delimited rows contain round, job, build, reset index, run
index, frequency, elapsed ticks, calibration ticks, reductions and
scheduler collections. Next are 14 count/tick pairs for loop compilation,
continuation compilation, chain compilation, publication, GC, call setup,
loop wrapper, continuation wrapper, native leaf, chain leaf, return,
interpreter constructors, binary construction and native construction.
The tail contains sites, native reductions, committed words, pauses,
resumes, entries, returns, continuations, later-arm exits, batches,
completed chains and suspended chains. The stock tables contain round,
job, executable, index, elapsed nanoseconds and reductions.

[build.rc](build.rc) selects builds 0 through 7 for wall, compilation
and GC, frames, wrappers, leaves, interpreted allocation, native
construction and an empty native bracket. [paired.rc](paired.rc) reverses
their order on alternate rounds. [sparse.rc](sparse.rc) replaces builds
2 through 5 for the independent warm check.
