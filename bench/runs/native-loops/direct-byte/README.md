# Direct-byte matches on Day 9

Both images use checked flat-grid reads. The control constructs the ok tuple and the candidate passes the byte directly into the match. Each host used one executor, one scheduler, inline GC and the same input for both images. Limb used the ARM64 AVL JIT. Zombie used the amd64 interpreter. Round zero warmed up both images. The remaining 16 pairs alternated order and timed launch through exit.

| Host | Part | Tuple median ms | Direct median ms | Median paired saving | GC collections |
|---|---|---:|---:|---:|---:|
| limb | 1 | 568.51 | 545.22 | 22.76 ms (4.03%) | 338 to 322 |
| limb | 2 | 921.94 | 880.73 | 40.90 ms (4.43%) | 421 to 395 |
| zombie | 1 | 1863.88 | 1810.85 | 49.79 ms (2.71%) | 338 to 322 |
| zombie | 2 | 3078.37 | 2991.33 | 89.81 ms (2.94%) | 421 to 395 |

The direct-byte image won all 16 pairs in each row. Every run returned 8028864417 for Part One and 8755174052 for Part Two. Both hosts passed the full suite and native checks. The collection counts come from the warmup diagnostics. For paired savings, compute the difference and percentage within each measured round before taking the median. [Individual trials](trials.tsv)
