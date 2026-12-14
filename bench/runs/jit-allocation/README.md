# M36 native construction on limb

Nervous ran inside the ARM64 9front guest with one scheduler. Before
uses the loop compiler from 7440e042 and after uses [M36](../../../milestones/36-native-allocation.md).
Both have the loop JIT enabled. One warmup pair preceded 24 measured
pairs with alternating order, fixed saved bytecode, AVL off and the
ordinary heap policy. Times in ms are medians around nvmachinerun,
including JIT compilation. Forest includes reading the open input and
building the grid. The Erlang column is an independent native macOS
OTP 29 JIT run with one scheduler, one warmup and 24 measured trials.
The two systems have different runtimes, operating systems and I/O.

| Job | Before | After | Erlang | After wins vs before | Native words after |
|---|---:|---:|---:|---:|---:|
| Forest main | 2.544 | 2.535 | 0.361 | 12/24 | 141 |
| Forest part2 | 6.564 | 6.602 | 7.439 | 11/24 | 0 |
| Sonar | 2.650 | 2.599 | 5.263 | 15/24 | 0 |
| Build 5,000 pairs | 0.682 | 0.324 | 0.106 | 24/24 | 29,598 |
| Build and sum | 0.744 | 0.361 | 0.125 | 24/24 | 29,598 |

## Interpretation

Forest main still takes 7.02 times the Mac time. The median paired
saving was 0.0006 ms. Only the 141 empty lists at row boundaries were
constructed natively. Both Forest searches call another loop (corners
or tilted) before storing a new tree. Those continuations still run
in the interpreter. Sonar generates the input list once using remainder,
an unsupported loop operation. Its hot scan consumes a list and returns
a tuple at the end. The small time differences on part2 and Sonar cannot
be attributed to native allocation. Neither ran a native constructor.

The last two rows exercise this mechanism directly. Both build a list
of 5,000 two-element tuples, with six heap words per point. The first
checks the first two points and a peer reply. The second sums them all,
retaining an independent payload, with a peer runnable during the scan.
Both charged the same reductions before and after (55,053 and 115,064)
and performed five collections. The builder improved 2.10x and the
combined job 2.06x. These changes closed 62% of each previous time gap
with the corresponding Mac run, using differences of medians.
The remaining time includes GC and scheduler costs.

## Repeat

Start at the project root on limb with the private Forest map in `input`
(SHA1 175c67530eaec99dc01a07505d768d4e6a7bfb01), on a fixed kernel
as described in the [JIT guide](../../../tools/jit/README.md):

Use the original reader and the allocation-only executor in scratch.
The M35 compiler needs the matching M35 header and executor. Mount
git/fs first and build the current launcher with `mk`.

```rc
d=/tmp/nervous-allocation-$pid
mkdir $d && mkdir $d/src || exit scratch
cp input $d/input &&
tar cf $d/src.tar cmd include lib tools mkfile &&
@{cd $d/src && tar xf ../src.tar} &&
patch -d $d/src -p 0 <bench/runs/grid-bulk/control.patch || exit reader
./nervous -L $d/src/lib -c examples/foggy_forest.nv >$d/forest.nvb || exit forest
./nervous -c bench/sonar-list.nv >$d/sonar.nvb || exit sonar
./nervous -L $d/src/lib -c tests/jit/loops.nv >$d/loops.nvb || exit loops
old=.git/fs/object/7440e0424f11ad03b0aa5aa9bab394008c08462f/tree
cp $old/lib/loopjit.c $d/old.c || exit baseline
for(f in lib/exec.c lib/loopjit.c include/nvavljit.h)
    cp $old/$f $d/src/$f || exit old
patch -d $d/src -p 0 <bench/runs/jit-frames/baseline.patch || exit allocation
cp bench/runs/jit-allocation/series.rc $d/series.rc || exit driver
@{cd $d/src && rc $d/series.rc $d $d/old.c}
```

The file $d/timing/trials corresponds to [limb.tsv](limb.tsv).
Columns are round, job, version, ns, dispatches, total reductions,
collections, sites, batches, native reductions, pauses, resumes and
committed native words. The old compiler has no native allocation
counter and reports zero here. Round zero is the warmup.

On the Mac copy [transfer.erl](../arm64-jit-calls/transfer/transfer.erl),
[sonar_ref.erl](../arm64-jit-calls/resumption/sonar_ref.erl) and
[heap_ref.erl](heap_ref.erl) into a scratch directory with the same
input as forest.in. Run the following there:

```sh
erlc transfer.erl sonar_ref.erl heap_ref.erl
erl +S 1:1 -noshell -s transfer run -s sonar_ref run -s heap_ref run -s init stop >all.tsv
awk '$2!="count"' all.tsv >mac.tsv
```

The [Mac columns](mac.tsv) are round, job, answer and ns. Both
harnesses check the answers. Run [report.py](report.py) with Python 3
beside the two sample files to check counts and summarize the medians.
