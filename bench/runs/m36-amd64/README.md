# Foggy Forest on zombie with M36 and bulk input

Both improvements carried over to 9front AMD64. Relative to M35 with
the actor reader, the combined change saved 64.1% on Part One and 17.6%
on Part Two. Both answers (327 and 1242) matched in every run.

| Stage | Reader | Part One median ms | Part Two median ms |
|---|---|---:|---:|
| m35 | actor | 6.365 | 16.678 |
| alloc, native constructors | actor | 6.396 | 16.932 |
| frames, plus native calls and returns | actor | 5.363 | 15.447 |
| matches, full M36 | actor | 4.015 | 15.516 |
| bulk, full M36 | local | 2.285 | 13.740 |
| off, same binary with loop JIT disabled | local | 26.355 | 289.842 |

| Change | Part One time saved | Faster pairs | Part Two time saved | Faster pairs |
|---|---:|---:|---:|---:|
| M35 to M36 with identical bytecode | 36.9% | 32/32 | 7.0% | 25/32 |
| Reader change with identical M36 binary | 43.1% | 32/32 | 11.4% | 29/32 |
| Both changes | 64.1% | 32/32 | 17.6% | 31/32 |

Percentages compare medians. The median paired savings from bulk input
were 1.726 and 1.777 ms. The [limb trials](../grid-bulk/README.md)
used the same two bytecode images and saved 38.4% and 9.4% respectively.
Compare changes within each machine. The machines differ in CPU and OS
environment.

## What helped

Allocation alone was slightly slower on both parts. It allocated only
141 native words on Part One and none on Part Two. Calls helped both.
Keeping checked grid matches live across arms saved a further 25.1%
on Part One. Part Two never took that path and its median rose 0.4%.

The bulk library change includes the first row width scan. For both
parts it cut spawned processes from three to two and counted VM messages
from 286 to zero. Median collections fell from 126 to 10 on Part One
and from 125 to 9 on Part Two. Input still goes through the device.
The reader comparison measures the entire library change.

## Acceptance on zombie

A clean 6c build passed `mk tests`, `mk jit-check` and the full
`tests/run.rc` suite with the JIT launcher as `./nervous` in a scratch
tree and both JIT switches set to 1. The grant oracle checked 221,648
boundaries. Slice checks covered 243 overlapping pauses, 523 collections
and 160 tiny retries. Moving GC on either side of the match call, peer
progress, fallback and multicore shutdown passed. Reader checks covered
CRLF across a 4 KiB refill, 8193-byte rows, a final unterminated row,
interactive cancellation, owner exit, sticky EOF and errors.

## Method and reproduction

[series.rc](series.rc) builds four timed executables with 6c. It
reconstructs the calls and allocation stages using the existing
[match control](../jit-match/control.patch) and
[allocation control](../jit-frames/baseline.patch) in scratch.
Each invocation uses one scheduler, normal GC and the AVL JIT disabled.
The timer brackets `nvmachinerun`, including reads from the open input,
grid construction, JIT compilation and search. Launch and bytecode
compilation are outside the timer. Round zero warms each combination.
The 32 measured rounds reverse the order of all six modes on alternate
rounds.

From this revision on 9front with git/fs mounted, a built `./nervous`
and the original private map in `input`, use a fresh scratch directory.

```rc
d=/tmp/nervous-m36-forest
old=.git/fs/object/7440e0424f11ad03b0aa5aa9bab394008c08462f/tree
mkdir $d || exit scratch
mkdir -p $d/m35/lib $d/m35/include $d/control/lib
for(f in lib/exec.c lib/loopjit.c include/nvavljit.h)
    cp $old/$f $d/m35/$f || exit old
cp input $d/input &&
cp lib/*.nv $d/control/lib/ &&
patch -d $d/control -p 0 <bench/runs/grid-bulk/control.patch &&
./nervous -L $d/control/lib -c examples/foggy_forest.nv >$d/before.nvb &&
./nervous -L lib -c examples/foggy_forest.nv >$d/after.nvb &&
sha1sum $d/input $d/before.nvb $d/after.nvb &&
rc bench/runs/m36-amd64/series.rc $d
```

For this run limb prepared the fixtures and zombie built the executables.
The SHA1 values were `175c67530eaec99dc01a07505d768d4e6a7bfb01` for the
map, `7e92c28327cad5d60882ebe22658da360a3a3ff8` for the actor image
and `2c5782d1f13b9c440d8a51ca7253803d3863faa4` for bulk.

The driver's `$d/timing/trials` is [zombie.tsv](zombie.tsv). Each
space-separated row records round, entry, mode, nanoseconds, reductions,
native reductions, dispatches, collections, processes, messages, sleeps,
sites, batches, pauses, resumes, native heap words, frame entries,
returns, continuations and exits after another match arm. Run
`python3 report.py` alongside the data on the host to check the counters
and regenerate the comparison. Pauses balanced resumes throughout.
Part One and Two respectively used 2,015,493 and 34,194,560 reductions
with the actor image, 1,748,415 and 33,927,482 with bulk. Counts agreed
across all executors using the same image.
