# Forest with bulk grid input on limb

Part One finished in under a millisecond in 44 of 64 trials. Its pooled
median was 0.948 ms. Both parts improved in every matched pair. The
change is in the [source library](../../../docs/collections.md#byte-grids).
It works with ordinary execution. These timings use the opt-in loop JIT.

| Median milliseconds | Previous reader | Bulk cursor | Time saved | Mac Erlang |
|---|---:|---:|---:|---:|
| Part One | 1.539 | 0.948 | 38.4% | 0.357 |
| Part Two | 6.118 | 5.540 | 9.4% | 7.437 |

The two series measured 0.977 and 0.899 ms for Part One, with 21 and 23
of 32 runs under 1 ms respectively. The corresponding Part Two medians
were 5.545 and 5.524 ms. These are elapsed times for complete VM runs. An individual invocation can take longer.

## What changed

The old loader sent a request to a separate reader actor for each row,
with 256-byte device reads. The new loader uses a cursor in the calling
actor and asks the same device for up to 4,096 bytes. It keeps an offset
in the current chunk, so taking a line does not copy the unread suffix.
The first row's width scan also advances an offset. Rows are still
validated before a single final join. Interactive readers keep their
existing request, close, monitoring and cancellation behavior.

| Part One median counter | Previous | Bulk |
|---|---:|---:|
| VM processes spawned | 3 | 2 |
| VM messages counted | 286 | 0 |
| Scheduler sleeps | 80 | 6 |
| Collections | 126 | 10 |

The message statistic covers actor traffic. Device I/O still uses
requests and replies. The different library bytecode changes the amount
of work and the scheduler boundaries. Part One had 2,015,493 reductions
before and 1,748,415 after. The Forest search source and VM are unchanged.

## Method

Limb ran ARM64 9front on Apple Virtualization, one scheduler, loop JIT
enabled, AVL JIT off and normal GC. In each series the same timer build
ran two saved images from the same Forest source and different library
versions. The timer brackets nvmachinerun, including input through an
already-open descriptor, JIT compilation, grid construction and search.
Compilation of the saved images and process launch are excluded. Each
series alternates order for 32 measured pairs after a warmup pair.
The driver requires 327 and 1242, active native work and balanced JIT
pauses and resumes.

For comparison, native macOS OTP 29 with one scheduler ran the same
input, one warmup and 24 measured trials per part. Nervous took 2.66
times the Mac time for Part One and 0.74 times for Part Two. The
comparison includes differences in operating system, I/O and VM setup.

## Repeat

Use the matching checkout, a [supported kernel](../../../tools/jit/README.md)
and the original 20,021-byte input with SHA1
175c67530eaec99dc01a07505d768d4e6a7bfb01. From the project root run

```rc
mk
d=/tmp/nervous-grid-bulk-$pid
mkdir $d
cp input $d/input
rc bench/runs/grid-bulk/series.rc $d
```

The [driver](series.rc) applies [control.patch](control.patch) only to
scratch copies of the libraries. Both generated images matched the
independently saved images byte for byte. The SHA1 values were
7e92c28327cad5d60882ebe22658da360a3a3ff8 before and
2c5782d1f13b9c440d8a51ca7253803d3863faa4 after.

The file `$d/timing/trials` corresponds to [limb.tsv](limb.tsv).
Repeat in a fresh directory for [repeat.tsv](repeat.tsv). Fields are
round, entry, reader version, nanoseconds, total reductions, native
reductions, dispatches, collections, processes spawned, messages sent,
scheduler sleeps and native exits after another match arm. Round zero
is the warmup.

For [mac.tsv](mac.tsv), copy [transfer.erl](../arm64-jit-calls/transfer/transfer.erl)
and the same map named forest.in into a scratch directory on the Mac.

```sh
erlc transfer.erl
erl +S 1:1 -noshell -s transfer run -s init stop >all.tsv
awk '$2!="count"' all.tsv >mac.tsv
```

Run `python3 report.py` beside the three tables to check and summarize them.
