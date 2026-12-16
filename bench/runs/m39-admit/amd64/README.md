# Byte-based JIT admission on zombie

Zombie passed the [ordinary and JIT-enabled suites and JIT checks](saved/checks)
with 6c. The late sum-of-squares loop ran **6.30x faster** after six
fitting functions warmed up. All 12 matched pairs won. Throughput across
the three timed phases rose 33.6% with 10 wins out of 12. The
[ARM64 comparison](../README.md) found 6.65x and 34.6%.

## Warm timings

Median milliseconds on one AMD64 scheduler. Throughput is the median
of the 12 paired ratios. The launch order alternates. Each pair uses
the same [saved bytecode](saved/inputs), the 1,000 reduction quantum,
inline GC and child resumption off. The reference is f62e784c.
The comparison overlays the five [JIT source files](saved/source).
Both timed executables use the same [clock markers](../clock.patch).

| Phase | 16 sites | Byte admission | Throughput |
|---|---:|---:|---:|
| Five long fits, all phases | 132.310 | 131.333 | 1.006x |
| Six long fits, first | 61.811 | 61.949 | 1.022x |
| Late independent loop | 47.850 | 7.584 | 6.297x |
| Six long fits, again | 61.040 | 60.616 | 1.012x |
| Six long fits, all phases | 170.907 | 131.668 | 1.336x |
| Scan 32 leaves | 2.656 | 0.712 | 3.723x |
| Scan 64 | 7.046 | 1.463 | 4.835x |
| Scan 128 | 16.221 | 2.911 | 5.485x |
| Scan 192 | 24.524 | 4.294 | 5.715x |
| Scan 224 | 28.923 | 5.019 | 5.732x |
| Scan 256 | 33.111 | 5.739 | 5.769x |

Each scan size won 12 of 12 pairs. At 256 leaves the late phase
still fit. The executable had 260 sites and 154,112 loop bytes free
after that phase. AMD64 has 376 KiB available for loops before any
AVL publication. ARM64 starts with 95 KiB. The two architectures
also emit different amounts of code for each leaf.

The [production activity check](saved/activity) recorded AMD64 frame
transitions with no direct completions.

## Reserve and budget

The [extra check](reserve.rc) combines two banks to push past 256
leaves. For 448 and 512 leaves, 430 loop sites left just 192 bytes
available to loops. In the 512-leaf case the JIT exhausted its 512
attempts. A subsequent real AVL lookup still published, completed
34,678 native descents and left 1,024 bytes free for loops by returning
unused allowance. [Counts and results](saved/reserve) matched interpreter
answers and reductions. Separately, the backend test filled loop space
and published all eight reserved lookup blocks in each of eight lifetimes.

These are synthetic pressure tests. Compilation during warmup is
excluded. The [paired comparisons](saved/series)
matched interpreter answers, reductions and GC counts throughout.
See the [summary](summary) for all phases and paired wins.

## Reproduction

On limb, use a fresh private path on both hosts. The wrapper compares
source hashes and runs the suites before timing. It requires the
baseline in git/fs, an authenticated CPU connection and /mnt/term.

```rc
cd /usr/dave/work/nervous
rc bench/runs/m39-admit/amd64/replay.rc zombie /tmp/nervous-admit6-recheck
```

Copy the resulting saved directory from limb to the host. From this
benchmark directory run `python3 ../report.py --amd64 /path/to/saved`
or use `python3 ../report.py --amd64` for the archived data.
After verification remove only the private replay directory on each host.
