# M42 JIT probes on zombie

The prime-count gain carried over to 9front/amd64. The new JIT build
won all 20 blocks at each size and saved a median 102.9 ms at one million
(25.1%). It beat the standalone interpreter in 19 of 20 blocks at that
size. Forest kept its five sites and its large lead over the interpreter.

## Warm medians in milliseconds

| Workload | Stock | Old off | Old on | New off | New on | Paired old on / new on |
|---|---:|---:|---:|---:|---:|---:|
| Prime-count 250k | 65.131 | 78.892 | 85.063 | 59.739 | 60.035 | 1.422x |
| Prime-count 1M | 324.621 | 382.107 | 410.401 | 305.258 | 307.743 | 1.335x |
| Forest 1 | 25.360 | 25.893 | 1.668 | 24.920 | 1.622 | 1.030x |
| Forest 2 | 279.888 | 310.269 | 13.323 | 282.828 | 13.166 | 1.011x |

Prime-count still runs the divisor search in C. Both JIT builds made
four compilation attempts and published zero sites at one million.
Even with compilation disabled, the new binary saved 77.5 ms on that
workload. It can follow ordinary register calls and returns in the fast
interpreter. Enabling compilation now costs a paired median of 1.3 ms.
These comparisons include 6c code layout effects. They do not isolate
a per-probe cost. Every million-candidate run returned 78,498, charged
496,964,366 reductions, dispatched 496,956 times and collected zero times.

Forest 1 won all 20 pairs, saving 49 microseconds. Forest 2 won 12 of
20 with a 0.994x first pass and a 1.014x repeat. Treat it as flat.
The enabled build was 15.7x and 21.2x as fast as stock respectively.
All 2,000 answers and reduction counts matched across builds.

In both JIT builds, Forest charged 8,595,782 and 169,422,765 native
reductions per five trials. The new build sometimes used one extra
cold dispatch and one fewer batch (15 of 20 blocks for Part One, 14
for Part Two). Warm dispatches stayed at 1,811 and 34,937 per run.
The enabled builds collected 10 and 9 times per run respectively.

The [unmodified CLI check](cli.rc) used ten more pairs in alternating
order with fresh processes. Its [millisecond wall clock](saved/cli.tsv)
includes scheduler setup. Prime-count at one million fell from 413 to
305.5 ms. Both Forest builds reported medians of 3 and 14 ms.
All 60 answers and reduction counts matched.

## Checks and method

On zombie (9front/amd64), a clean 6c build passed `mk jit-check`,
the ordinary full suite and the full suite with both JITs enabled.
[Check excerpts](saved/checks) include checksum fairness under GC stress
and a heap limit, 2,336 boundaries and 176 moving collections. These
runs used the normal launcher and unmodified regression scripts.

Both [timed builds](build.rc) used the same M42 sources, except that
the old build restored `include/nvavljit.h`, `lib/exec.c` and
`lib/loopjit.c` from bf0e37a11840e120cf72e1b3f1f119ac7f09628c.
[Old hashes](saved/previous) and [current overlay](saved/source)
identify the inputs. The [bytecode and grid](saved/inputs) matched
the [Apple Silicon trial](../README.md). The grid stays private.

The [driver](run.rc) uses one scheduler, 1,000 reductions per quantum
and inline GC. Stock is the standalone interpreter. Off and on toggle
both JIT switches in each JIT executable. The [scratch launcher](timer.patch)
loads one image, then starts five fresh schedulers sharing the JIT sites.
It rewinds Forest input before each repeat and times `nvmachinerun`
with `nsec()`. This includes file reads, grid construction and any
compilation during execution. Loading, verification, root creation
and printing are outside the timer.

[First pass](saved/first.tsv) and [reverse pass](saved/repeat.tsv)
each rotate the five configurations through ten balanced orders.
The table pools the four warm trials per block (80 per cell).
Speedups and differences use the median of 20 comparisons of four-trial
block medians. The first trial is cold. Sites, batches and native
reductions cover all five trials and repeat on each row.

## Repeat

From the project root on limb with a built compiler, use a fresh
directory, the trusted CPU host and the original Forest input.

```rc
rc bench/runs/m42-probes/amd64/replay.rc /tmp/nervous/probes1 $host input
```

The [replay script](replay.rc) uses the M42 checkout and the base commit
above. It builds and tests in scratch directories on the CPU host, checks
the transfers and keeps the result files under `/tmp/nervous/probes1/saved`
on limb after success. On the Mac, run `python3 report.py` in this
directory to check the archived results, or pass two TSV paths to check
a fresh pair of timing series.
