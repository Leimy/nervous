# M31 · Flat and row-map byte grids

| Host and workload | Total, rows → flat (ms) | Paired saving | Read and build, rows → flat (ms) | Grid lookups, rows → flat (ms) |
|---|---:|---:|---:|---:|
| limb arm64, Foggy Forest | 510.85 → 349.70 | 31.37% | 6.74 → 5.72 | 254.19 → 97.82 |
| limb arm64, Hill Climbing | 2,213.18 → 1,720.57 | 22.37% | 20.24 → 18.33 | 630.67 → 144.82 |
| zombie amd64, Foggy Forest | 1,041.58 → 730.91 | 29.77% | 15.37 → 12.40 | 532.39 → 219.92 |
| zombie amd64, Hill Climbing | 4,647.80 → 3,649.46 | 21.52% | 43.91 → 40.09 | 1,331.48 → 349.25 |

Each total is a median of six runs following a warmup. Each saving is the median percentage reduction within matched pairs. Each host used one timer executable, one scheduler and inline GC for both saved modules. The sole module substitution was the byte-grid library; input and solver files were identical. Both hosts independently produced the same module and input hashes. Flat won all six pairs in every comparison. [Limb trials](limb/timings) · [Zombie trials](zombie/timings) · [Hashes](limb/hashes)

Component times come from four separate diagnostic runs per arm using the existing Hill Climbing probes. Each measures the full read call, including device waits, and counts every solver-level lookup. For lookup time the probes sample one call in each block of sixteen, vary the seed across runs, and extrapolate elapsed ticks. Those timings exclude managed GC. Component medians are estimates and come from different runs than the elapsed medians. [Limb profiles](limb/buckets) · [Zombie profiles](zombie/buckets)

Foggy Forest Part 2 used the 141×141 puzzle input with 1,316 trees. Both arms enumerated the same 865,270 candidate pairs, made 218,181 solver-level grid lookups, and returned 1,242. The 256×256 Hill Climbing fixture returned `${510, 255}` and made 392,191 grid lookups. Its FIFO and AVL visited set stayed the same.

Both hosts passed the full regression suite and the saved collection fixtures under forced inline and offloaded GC. [Limb validation](limb/validation.txt) · [Zombie validation](zombie/validation.txt)

## Reproduce

Build the project natively (`mk nervous`). From an empty scratch directory under /tmp, set `root` to the absolute project path. Copy the original forest map to `forest.in` for the recorded measurements. The hashes identify the personal input without publishing it. For a public smoke run, use the solid 7×7 sample and pass 196 as the optional expected forest count.

```rc
awk -v 'n=256' -f $root/bench/runs/hill-climbing/visited/sizes/fixture.awk >hill.in
rc $root/bench/m31-grid/run.rc $root
```

The runner builds native timer and diagnostic executables, compiles both solvers with each grid representation, verifies every answer, and records elapsed time, ticks, reductions, collections and sampled profiles. Its row-map overlay is private to the control compile. Run `python3 audit.py` beside the archived host directories to verify and summarize the recorded experiment. [Runner](run.rc) · [Control library](rowmap.nv) · [Audit](audit.py)

The [native Erlang comparison](erlang/README.md) measures prepared-grid traversal, bounds and corner checks separately, with refreshed prime and parity controls.

Compiling conjunctions in `if` conditions to direct branches reduced matched Foggy Forest search time by 20.3% on limb. [Compiler change and Erlang control](and-branches/README.md)

Compiling tagged result equality reduced the unchanged Foggy Forest search time by 5.1% on limb. [Compiler optimization and controls](eqpair/README.md)
