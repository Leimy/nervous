# M47. Fixed work with multiple schedulers

Warm milliseconds per wave. Each cell is the median of six block
medians. Lower is faster. The gain divides Nervous off by on.
The last column divides Nervous on by Erlang. Below 1 favors Nervous.

| Workload | Schedulers | Off | On | Erlang | Gain | On / Erlang |
|---|---:|---:|---:|---:|---:|---:|
| Fold | 1 | 55.570 | 3.887 | 7.472 | 14.30x | 0.52 |
| Fold | 2 | 37.918 | 4.778 | 2.908 | 7.94x | 1.64 |
| Fold | 4 | 28.682 | 4.862 | 1.332 | 5.90x | 3.65 |
| Hash map | 1 | 19.615 | 12.728 | 6.974 | 1.54x | 1.83 |
| Hash map | 2 | 13.853 | 9.688 | 3.778 | 1.43x | 2.56 |
| Hash map | 4 | 9.897 | 8.167 | 2.120 | 1.21x | 3.85 |
| Local service | 1 | 30.629 | 3.570 | 6.089 | 8.58x | 0.59 |
| Local service | 2 | 30.628 | 4.274 | 2.857 | 7.17x | 1.50 |
| Local service | 4 | 31.077 | 5.172 | 1.847 | 6.01x | 2.80 |

On one scheduler Nervous wins two workloads. At four, the JIT makes
every workload faster than its interpreter control. Only hash map
construction improves over a single JIT scheduler (1.56x). Fold timings
vary appreciably across blocks. For example, the one-scheduler JIT fold
block medians span 3.73 to 5.92 ms. See [each block](paired.tsv).
These are short local workloads in a VM versus a native host process
on the same Apple Silicon machine. The ratios include OS, scheduling,
compiler, data structure and virtualization differences.

## Work and checks

Each timed wave includes spawning the actors, constructing the inputs,
doing the work and collecting all 16 checked replies. There is no I/O
inside the timed section. Timing excludes VM startup and shutdown.

- Fold launches 16 actors. Each traverses a private 4,096-element list
  16 times with a captured multiplier. Total 1,048,576 visits, sum 6,444,023,808.
- Hash map launches 16 actors. Each builds an immutable map with 4,096
  spread keys and checks its size and two lookups. Total 65,536 inserts.
- Local service launches 16 client/server pairs. Each client makes 128
  sequential calls. Each reply checks a running sum over 256 elements.
  Total 2,048 round trips, sum 202,113,024. This is local actor messaging.

Nervous uses one verified image and the same driver in both modes.
The root records start and end markers in memory. The driver counts
empty receive attempts. In this image each costs three extra instructions
(`recvbegin`, `testatom`, `recvwait`). Raw reductions minus three times
those attempts agree for each workload across every block. Raw totals
are retained. No adjustment is made to time or scheduling.
The launchers use 1,000 reductions, inline GC and normal stealing.
One scheduler has the existing JIT. Two and four use the
[shared subset](../../../milestones/47-multicore-jit.md).
The driver checks send counts, answers, native activity and per-worker
accounting. Erlang uses the native macOS OTP 29 JIT (ERTS 17.1.1),
`+S N:N` with the online count checked at runtime.

Each scheduler order occurs once. Alternate the order of on/off
blocks and the host/guest order. Discard the first three of ten waves
per setting in each block. The TSV time is the median of seven waves.
Other fields count all ten, including warmup. `active` counts schedulers
with committed native work. `busiest_native` is the largest worker share
in reductions. `migrated_resumes` counts completed native retries for
which the previous native batch ran on another scheduler.

## Scaling evidence

All enabled multicore blocks used every worker. At four schedulers the
median busiest share of native work was 67.8% for fold, 43.1% for maps
and 57.6% for service. Equal shares would be 25%. Median native coverage
was 99.93%, 97.15% and 98.24% of raw reductions respectively. Reduction
coverage measures work charged, not elapsed time.

A separate cold launch of `./nervous-jit -p 4 -s -X many.nvb fold`
with the three JIT switches enabled illustrates the risk for short bursts.
Scheduler zero sent three wakes and handled all 20,771 dispatches in
roughly 5 ms. The others each received a wake and recorded about 4.8 ms
asleep with zero dispatches. One run cannot distinguish time before the
wake from time waiting to run after it. The multi-wave table above uses
persistent schedulers.

A separate diagnostic repeated 16 waves six times. Forcing shard locks
on one scheduler changed fold from 3.77 to 4.02 ms, maps from 12.64 to
12.62 ms and service from 3.54 to 3.91 ms. This measures uncontended cost.
At four schedulers, the fold made about 41,716 local lock acquisitions
per wave. The clock calls from timing every acquisition raised its median
from 4.16 to 24.29 ms in the diagnostic. Do not use those instrumented
times to attribute the gap. Investigate work placement and wakeups first.

## Repeat

On limb with the [fixed kernel](../../../tools/jit/README.md), use a new
private directory, from the project root.

```rc
mkdir /tmp/nervous-m47-run
rc bench/runs/m47-multicore/build.rc /tmp/nervous-m47-run
```

On the Mac in a fresh output directory with these benchmark sources,
`erlc`, `erl` and the limb bridge available, set `VZRUN` if the bridge is
outside `~/srcs/9vz/vzrun/vzrun`.

```sh
python3 /path/to/m47-multicore/run.py /tmp/nervous-m47-run
python3 /path/to/m47-multicore/run.py --summarize
```

The first command collects logs and writes `paired.tsv`. The second
rechecks existing logs offline. For the diagnostics run the following
on limb for each of `folds`, `builds`, `services`. Compare the last
13 waves per run, alternating the first two commands' order.

```rc
cd /tmp/nervous-m47-run
nervous_multijit=1
nervous_loopjit=1
nervous_avljit=1
./measure many.nvb folds 1 16
./diag many.nvb folds 1 16 locks
./diag many.nvb folds 4 16 locks
./diag many.nvb folds 4 16 profile
```

Remove only the private guest run directory after a successful run.
