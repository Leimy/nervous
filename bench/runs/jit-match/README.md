# Forest after preserving a checked result across pattern arms

The comparison uses the [M36 register-call JIT](../jit-frames/README.md)
as the control. Both executors run the same saved module on limb with one
ARM64 scheduler, the loop JIT on, AVL off, normal GC and the original
actor-based input reader with 256-byte chunks. Both answers and total
reduction counts matched in every run.

| Median ms | Before | After | Wins | Erlang on Mac |
|---|---:|---:|---:|---:|
| Part One | 2.1232 | 1.5694 | 32/32 | 0.3587 |
| Part Two | 6.1137 | 6.0927 | 21/32 | 7.4394 |

Part One saved 26.1% of elapsed time. The median paired saving was
0.5462 ms. The previous diagnostic that indexed the flat binary directly
took 1.52 ms. The unmodified source is now 49 microseconds above that
reference, recovering 91.8% of the target time saving. Part Two does
not take this path. Its median change was -0.3%. The Mac reference
used native OTP 29 with one scheduler. The respective ratios are
4.38x and 0.82x the Mac time. These ratios include OS and I/O differences.

## Why it helps

At a tree the first literal test fails. The next arm can reuse the
byte, restore the caller's full frame and dispatch the call to corners
without going back to the scan header. The compiler checks the verified
grid operations and pair patterns. It has no dependency on example or
function names. See [M36](../../../milestones/36-native-allocation.md)
for the publication rules and GC tests.

| Part One counters | Before | After |
|---|---:|---:|
| Total reductions | 2,015,493 | 2,015,493 |
| Native reductions | 1,864,906 | 1,949,842 |
| Interpreted grid calls from scan | 1,458 | 157 |
| Call exits after another arm | 0 | 1,306 |
| Native heap words | 3,861 | 13,008 |
| Collections | 127 | 126 |

The lookup counts come from eight pairs of separate diagnostic builds
that counted ordinary call instructions in scan. This module has scan
at function index one and its only ordinary call is the checked grid
read. Native call exits and the drop in ordinary calls count different
events. Budget boundaries can move. Part Two kept 34,194,560 reductions
and 34,119,357 native reductions. Pauses and resumes balanced throughout.

The first implementation added a word to every native snapshot. It
measured 1.570 ms on Part One but Part Two slowed from 6.112 to 6.220 ms.
The final version shares the prefix mask slot with the borrowed frame
pointer until exit. An independent [series](repeat.tsv) of this version
measured 2.112 to 1.563 ms and 6.141 to 6.083 ms. Treat small Part Two
differences as noise. This experiment does not isolate code layout.

## Reproduce

Start at the project root with the private input (SHA1
175c67530eaec99dc01a07505d768d4e6a7bfb01) on a fixed ARM64 kernel.

Restore the reader from this experiment in scratch before compiling
Forest. Build the current launcher with `mk` first.

```rc
d=/tmp/nervous-match-$pid
mkdir $d && mkdir $d/src || exit scratch
cp input $d/input &&
tar cf $d/src.tar lib &&
@{cd $d/src && tar xf ../src.tar} &&
patch -d $d/src -p 0 <bench/runs/grid-bulk/control.patch || exit reader
./nervous -L $d/src/lib -c examples/foggy_forest.nv >$d/forest.nvb || exit forest
rc bench/runs/jit-match/series.rc $d
```

The [script](series.rc) builds both executors in scratch. The included
[reverse patch](control.patch) recreates the intermediate control
lib/loopjit.c (SHA1 9282aa08ae9b525f65d4ca87b31a76c1f591e75d).
The saved Forest image had SHA1 7e92c28327cad5d60882ebe22658da360a3a3ff8.
The timer covers nvmachinerun, including input, grid construction and
JIT compilation. Order alternates after a warmup pair. The two outputs
in $d/timing are [timed.tsv](timed.tsv) and [probe.tsv](probe.tsv).
Columns are round, job, build, nanoseconds, total and native reductions,
pauses, collections, native words, call exits, later-arm exits and
ordinary scan lookups. Only the probe builds count lookups. Round zero
is the warmup. The script checks 327 and 1242.

For [mac.tsv](mac.tsv) run [transfer.erl](../arm64-jit-calls/transfer/transfer.erl)
in a temporary directory with the input as forest.in. Columns are round,
job, answer and nanoseconds.

```sh
erlc transfer.erl
erl +S 1:1 -noshell -s transfer run -s init stop >all.tsv
awk '$2!="count"' all.tsv >mac.tsv
```

Use `python3 report.py` beside the tables to verify the samples, including
the counters from the independent series, and print medians.
