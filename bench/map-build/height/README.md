# Measuring the maps.put height shortcut

Each pair compares the same executable with two saved images. Only
`lib/maps.nv` changes. The control uses the map from `1e8a8ce6`.
The candidate checks the height of the changed child before deciding
whether to call `balance`. It still creates an immutable parent with an
updated count. See [maps](../../../docs/collections.md#maps).

## Results

Warm medians in milliseconds, before and after. Each cell uses 12
matched blocks and 48 measured actors per version.

| Workload | limb, ARM64 at 1e8a8ce6 | limb, ARM64 with runtime work | zombie, AMD64 with runtime work |
|---|---:|---:|---:|
| Ascending inserts | 26.22 to 23.27 | 12.53 to 11.07 | 29.99 to 26.25 |
| Descending inserts | 25.82 to 23.33 | 12.44 to 10.84 | 28.92 to 25.57 |
| Mixed keys | 49.25 to 39.91 | 24.51 to 20.63 | 57.09 to 48.07 |
| Replacements | 23.91 to 18.26 | 11.57 to 9.38 | 26.90 to 21.39 |
| Build and 256 folds | 170.03 to 166.95 | 27.53 to 26.23 | 69.14 to 65.19 |
| Ascending, JIT off | 26.18 to 23.33 | 12.62 to 11.24 | 30.16 to 26.24 |

[front.tsv](front.tsv) isolates the library change on the committed
runtime. It won 12 of 12 pairs on each construction and update case,
and 10 of 12 on the full fold. [trials.tsv](trials.tsv) records the
two-machine study with four-argument register tail calls, recursive
JIT work and accessor inlining present on both sides of every pair.
The candidate won all 12 pairs for each workload on each machine.
These runtime changes were separate work. Compare within a column.

Ascending construction fell from 5,272,610 to 3,878,030 reductions.
Keeping the two rebuilds in tail-called helpers reduced the recursive
frame from 37 to 36 registers. The stack reserved 1,024 eight-byte
words on all measured tasks. A draft that rebuilt inline needed 2,048.
In the two-machine study, a 257-key test passed at the nine tested
heap limits from 2,432 through 4,096 words and returned `system_limit`
at 2,048 and 2,304 words for both versions.

## Repeat

Run from the project root on 9front/arm64 or 9front/amd64. The script
builds a private copy under /tmp/nervous, compares complete printed
trees and removes its build directory on success. An optional argument
supplies a baseline maps.nv when Git history is unavailable.

```rc
mkdir -p /tmp/nervous
rc bench/map-build/height/run.rc > /tmp/nervous/height-results.tsv
```

On a host with Python 3 you can
check a captured TSV or the recorded data with the report script.

```sh
cd bench/map-build/height
python3 report.py front.tsv trials.tsv
```

Each row describes one process. The driver loads the image once, then
times five fresh tasks from root spawn through scheduler completion.
One scheduler uses a 1,000-reduction quantum. Order alternates each
block. The report excludes the first task and counts wins by comparing
the medians of the four remaining tasks in each pair. Site and native
reduction totals cover the whole process. Stack capacity comes from a
separate diagnostic executable.

Ascending and descending runs insert 4,096 keys. The zero-fold build
returns zero. The full workload returns 6,444,023,808. The mixed case
inserts 4,096 permuted integer and tuple keys and updates each once.
The replacement case keeps the initial 1,024-key version through four
passes and sums both versions. See [mix.nv](mix.nv) and [other.nv](other.nv).
