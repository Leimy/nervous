# M36 calls across VM frames on limb

The [M36 allocation run](../jit-allocation/README.md) showed that Forest
still left generated code when storing a tree after a helper call.
This run compares the allocation-only JIT with the same JIT extended
to enter, return and continue across ordinary VM frames. Both builds
use one scheduler, the loop JIT, AVL off and the ordinary heap policy.

| Workload | Before ms | After ms | Mac Erlang ms | After wins vs before |
|---|---:|---:|---:|---:|
| Forest Part One | 2.519 | 2.089 | 0.358 | 24/24 |
| Forest Part Two | 6.621 | 6.161 | 7.449 | 24/24 |
| Sonar | 2.633 | 2.532 | 5.216 | 21/24 |
| Call, build and reply | 0.311 | 0.290 | 0.042 | 23/24 |
| Build 5,000 pairs | 0.360 | 0.369 | 0.103 | 7/24 |
| Build and sum | 0.413 | 0.416 | 0.123 | 10/24 |

One warmup pair preceded 24 alternating pairs per workload on ARM64
9front. Medians time nvmachinerun including JIT compilation, with fixed
saved bytecode. Forest includes reading the open input and building the
grid. The independent Mac run used native Erlang/OTP 29 with its JIT and
one scheduler, one warmup and 24 trials. The two platforms have different
OS, I/O and runtime costs. The paired Nervous comparison isolates the
compiler and executor changes better than the cross-platform ratios do.

Forest Part One saved 17.1% of elapsed time. Its ratio to Erlang fell
from 7.03 to 5.83, closing 19.9% of the old time difference. Part Two
saved 6.9% and Sonar 3.8%. Both already beat these Erlang references.
The median paired savings were 421, 454 and 86 microseconds respectively.
The two short constructor controls got slightly slower. Neither exercises
repeated native frame entry. The call-heavy fixture does, but still
takes 6.88 times the Mac time.

## What ran

| Job | Answer | Reductions | Register entries | Tail entries | Native returns | Continued | Native words before / after |
|---|---|---:|---:|---:|---:|---:|---:|
| main | 327 | 2,015,493 | 1,229 | 0 | 1,299 | 1,240 | 141 / 3,861 |
| part2 | 1242 | 34,194,560 | 1,204 | 0 | 1,306 | 1,233 | 0 / 7,398 |
| sonar | 262144,264192 | 17,279,517 | 0 | 990 | 0 | 928 | 0 / 0 |
| through_fair | 64 | 78,064 | 966 | 0 | 985 | 917 | 0 / 5,502 |

After a call to corners or tilted, the compiled continuation can now
allocate the list cell or tuple and cell before the next iteration.
Sonar's score tail-calls scan. Its final tuple still requires ordinary
execution, and the caller can continue natively after that interpreted
return. These counters measure independent events. The [JIT guide](../../../tools/jit/README.md)
describes the limits. Answers and total reductions matched, and scheduled
pauses balanced resumes in every trial. Dispatch counts can change.

## Repeat

Run from the project root on limb with a fixed kernel and the same
private Forest input (SHA1 175c67530eaec99dc01a07505d768d4e6a7bfb01).
The allocation-only build was an intermediate working tree. Recreate
its three control files in scratch from M35 and the included
[allocation patch](baseline.patch). The patched lib/loopjit.c has SHA1
221935e1b64d4bb477cc0d784baeefbddcbca183. The other two files are
unchanged from M35. This patch is for the benchmark control only.

Restore the original reader and the pre-match JIT in scratch for the
frames build. Mount git/fs first and build the current launcher with `mk`.

```rc
d=/tmp/nervous-frames-$pid
mkdir $d && mkdir $d/src || exit scratch
cp input $d/input &&
tar cf $d/src.tar cmd include lib tools mkfile &&
@{cd $d/src && tar xf ../src.tar} &&
patch -d $d/src -p 0 <bench/runs/grid-bulk/control.patch || exit reader
./nervous -L $d/src/lib -c examples/foggy_forest.nv >$d/forest.nvb || exit forest
./nervous -c bench/sonar-list.nv >$d/sonar.nvb || exit sonar
./nervous -L $d/src/lib -c tests/jit/loops.nv >$d/loops.nvb || exit loops
old=.git/fs/object/7440e0424f11ad03b0aa5aa9bab394008c08462f/tree
mkdir $d/control && mkdir $d/control/lib $d/control/include || exit control
patch -d $d/src -p 0 <bench/runs/jit-match/control.patch || exit frames
for(f in lib/exec.c lib/loopjit.c include/nvavljit.h)
    cp $old/$f $d/control/$f || exit old
patch -d $d/control -p 0 <bench/runs/jit-frames/baseline.patch || exit allocation
cp bench/runs/jit-frames/series.rc $d/series.rc || exit driver
@{cd $d/src && rc $d/series.rc $d $d/control}
```

The [limb rows](limb.tsv) come from $d/timing/trials. Fields are round,
job, version, nanoseconds, dispatches, reductions, collections, sites,
batches, native reductions, pauses, resumes, committed native words,
register entries, native returns, continuations and tail entries.
Round zero is the warmup. To reproduce the older allocation-only study,
run its harness in a scratch tree with these three control files in place.

On the Mac copy [transfer.erl](../arm64-jit-calls/transfer/transfer.erl),
[sonar_ref.erl](../arm64-jit-calls/resumption/sonar_ref.erl),
[heap_ref.erl](../jit-allocation/heap_ref.erl) and [frame_ref.erl](frame_ref.erl)
into a scratch directory with the same input named forest.in.

```sh
erlc transfer.erl sonar_ref.erl frame_ref.erl heap_ref.erl
erl +S 1:1 -noshell -s transfer run -s sonar_ref run -s frame_ref run -s heap_ref run -s init stop >all.tsv
awk '$2!="count"' all.tsv >mac.tsv
```

The [Mac rows](mac.tsv) give round, job, answer and nanoseconds.
Run `python3 report.py` with the two sample files beside the script.
