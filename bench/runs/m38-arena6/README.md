# Shared AMD64 JIT arena

The AMD64 backend now packs variable-length blocks from the loop and
AVL compilers into one executable segment. The regular launcher stays
interpreted. Direct native calls remain ARM64-only. The allocation
change adds no actor state or backoff.

## Why order mattered

The [baseline trace](zombie/base) showed five successful executable
segment attachments. Each of the next three returned "virtual memory
allocation failed". Both orders spent the first two slots on the input
scanner and row width. Part One first gave the other three to scan,
corners and the return into scan. The loop over tilted squares then
ran in the interpreter. With Part Two first, forest, tilted and the
return into forest took those slots instead.

The [arena trace](zombie/arena) shows all eight publications in both
orders. Together they use 7,213 code bytes, or 7,488 after alignment.
Both answers stayed (327, 1242) at 35,541,863 reductions. Limb compiled the saved
bytecode once for both AMD64 builds. [Input hashes](zombie/inputs)

## Integrated measurements

We ran 16 matched process pairs for each workload with alternating
build order and 24 jobs per process. Warm times are medians of the
last four jobs averaged within each process. Speedups are medians of
paired time ratios. [Full AMD64 results](zombie/summary)

| Warm workload on zombie | Before ms | Shared arena ms | Speedup | Wins of 16 |
| --- | ---: | ---: | ---: | ---: |
| Forest, Part One first | 297.941 | 15.340 | 20.260x | 16 |
| Forest, Part Two first | 39.019 | 15.739 | 2.507x | 16 |
| Loops then AVL | 16.109 | 10.391 | 1.556x | 16 |
| AVL then loops | 10.513 | 9.736 | 1.073x | 13 |
| through_fair | 0.320 | 0.319 | 1.001x | 9 |

Part One first went from 1,721,005 to 35,488,079 native loop reductions
and from 145 to 11 collections. The reverse order fell from 27 to 10
collections. With loops first the [production launch](zombie/real)
went from zero to 34,668 native AVL descents. Both publication orders
now reach eight loop sites and one AVL site. The two-site through_fair
control kept its native work and four collections.

The [ARM64 control](limb/summary) ran identical backend code on both
sides. All five workloads matched in native work, dispatches and
collections across all 24 job positions. Warm Forest with Part One
first took 5.45 and 5.47 ms on limb.

The earlier [prototype measurements](summary) and [patch](arena6.patch)
are retained for comparison. The integration driver reads the active
source files directly.

## Storage and checks

One address range serves both the loop and AVL JITs. On first use
reserve 388 KiB of virtual address space. This allows 16 loop and eight
AVL sites at up to 16 KiB each, plus one leading 4 KiB page. The
leading page keeps the existing workaround for older segflush rounding.
Start each flush on a page boundary and include every byte through the
end of the block. Publication advances the cursor only on success.
Code stays at a fixed address until the last release. The allocator
assumes the current single-scheduler JIT lifetime. This test did not
measure resident memory or run an old kernel.

Both machines built [the same archive](zombie/source) and passed the
ordinary suite, mk jit-check and the full JIT-enabled suite. The common
test executes 24 maximum-operation blocks across eight lifetimes,
forces attach and flush failures, checks partial release, and runs
loop and AVL code in both orders. Existing compiler warnings include
divisor and unsigned complement widening.

| Host | Ordinary | JIT checks | JIT-enabled |
| --- | --- | --- | --- |
| limb | [Passed](limb/ordinary.txt) | [Passed](limb/jit.log) | [Passed](limb/enabled.txt) |
| zombie | [Passed](zombie/ordinary.txt) | [Passed](zombie/jit.log) | [Passed](zombie/enabled.txt) |

## Repeating the test

Use the Nervous checkout on limb with the Forest data in input. This
uses the original AMD64 allocator and the same native continuation as the
[M38 continuation driver](../m38-continuation/README.md). The following
commands require a new directory on each machine. The transfer includes
the local puzzle input, which stays out of the results.

```rc
cd /usr/dave/work/nervous
d=/tmp/nervous-amd64-recheck
rc bench/runs/m38-arena6/setup.rc $d
cd $d
rc validate.rc
cd /tmp
rcpu -h zombie -c '
    d=/tmp/nervous-amd64-recheck
    mkdir $d && cd $d && cp /mnt/term^$d/send.tar . &&
    tar xf send.tar && rc validate.rc'
```

Copy the limb and zombie result directories to the host. Run
`python3 report.py /path/to/limb` and `python3 report.py /path/to/zombie`.
The script also accepts the saved limb and zombie directories here.
Without arguments it checks the earlier prototype. Remove only the
private scratch directories after review.

The baseline and integrated runtime use separate builds with the
same compiler on each host (6c on zombie and 7c on limb).
Trace builds log publication attempts outside the timed runs. The
driver checks production launches against the interpreter before
timing fresh workers with one scheduler and both JIT switches enabled.
It checks every result and total reduction count and compares the first
timed counters with the production launch. Time spans the first root
dispatch through NvDone, including any compilation, scheduling and GC
inside that interval. Saved rows contain entry, pair, build (0 baseline,
1 integrated), worker index, worker ticks, whole run ticks, reductions,
collections, dispatches, published loop sites, native loop reductions
and counter frequency in Hz. Zombie uses nsec. Limb uses a serialized
ARM64 counter. The prototype rows omit the final field and use ns.
