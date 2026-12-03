# Hill Climbing visited sets as grids grow

The packed bitset overtook the byte-per-cell set by 128 × 128 on limb. At 256 × 256 it finished in 1.378 s, compared with 2.255 s for the byte set and 2.527 s for the AVL map. Each size's winner won all 12 matched timing blocks. The same-session 64 × 64 control reproduced the byte set's earlier win. The measurements put the crossover somewhere between 64 and 128 cells per side for this terrain.

| Grid | AVL map | Byte set | Packed bitset | Paired advantage of winner over runner-up |
|---|---:|---:|---:|---:|
| 64 × 64 | 129.30 ms | 66.98 ms | 69.20 ms | Byte by 2.27 ms |
| 128 × 128 | 561.67 ms | 343.24 ms | 286.63 ms | Packed by 55.63 ms |
| 256 × 256 | 2,527.35 ms | 2,254.94 ms | 1,377.94 ms | Packed by 877.18 ms |

Times are medians from the production executor. The advantage is the median within-block difference. At 256 × 256 the packed version was 1.64× as fast as the byte version and 1.83× as fast as the AVL map. [All medians and quartiles](analysis.txt) · [64 trials](trials-64) · [128 trials](trials-128) · [256 trials](trials-256)

## Where the difference came from

Six separate diagnostic blocks per size timed visited lookups, visited inserts and managed GC. The library columns exclude overlapping GC and include descendants. Times are direct medians in milliseconds from the diagnostic binary.

| Grid | Set | Lookup | Insert | GC | Managed collections |
|---|---|---:|---:|---:|---:|
| 128 × 128 | AVL | 93.55 | 222.14 | 18.16 | 1,840 |
| | Byte | 25.99 | 30.15 | 55.75 | 6,531 |
| | Packed | 25.23 | 10.93 | 17.29 | 3,697 |
| 256 × 256 | AVL | 434.96 | 1,028.96 | 80.18 | 6,618 |
| | Byte | 215.54 | 299.19 | 753.72 | 32,946 |
| | Packed | 133.74 | 97.95 | 143.29 | 14,009 |

On the 256 grid the packed version saved about 610 ms in managed collection, 201 ms inside visited inserts, and 82 ms inside visited lookups in the diagnostic runs. Independently measured components and baseline medians need not add up exactly.

Both dense modules mark a new cell by rebuilding their immutable binary. With 65,536 cells, each byte-set result is 64 KiB and each bitset result is 8 KiB. Summing final result lengths over 65,536 inserts gives **4 GiB versus 0.5 GiB**. Reads also copy. In both saved modules the sized wildcard prefix in `get` compiles to `binbinget`, which calls `nvbin` to allocate and copy the skipped bytes. The exact neighbor IDs on this traversal imply **7.97 GiB versus 1.00 GiB** of such prefix payload. These are calculated logical byte counts. They exclude intermediate insert binaries, allocator overhead and collector traffic. The bit tests add instructions, but the smaller binaries more than pay for them at both larger sizes. [Byte set](../byteseen.nv) · [Packed bitset](../bitseen.nv) · [Audit calculation](audit.py)

## Matched work

Each grid retains the original slope, start and goal. The queue, grid library, BFS code, three saved modules, and production runtime came from the same build used for every size. All three module SHA-1s match the prior study. The run used limb (9front/arm64), one scheduler, ordinary inline GC and enabled counted loops. The input file was supplied via `-I`. Timing brackets `nvmachinerun`, including reading the input and scanning for endpoints. Each group of six matched blocks ran every order of the three representations once. Each binary and representation had a warmup per size. The larger grids ran first, followed by the 64 × 64 control. [Module hashes](modules.sha1) · [Earlier comparison](../README.md)

| Grid | Answer | Cells dequeued and marked | Visited lookups |
|---|---|---:|---:|
| 64 × 64 | `${126, 63}` | 4,096 | 16,126 |
| 128 × 128 | `${254, 127}` | 16,384 | 65,022 |
| 256 × 256 | `${510, 255}` | 65,536 | 261,118 |

Every measured run checked both answers. Separate traces matched byte-for-byte across all three representations at each size. The trace check also verified that each cell appeared once at its Manhattan distance from the goal. The diagnostic audit checked the expected lookup, insertion, FIFO and neighbor counts on every run. None of the timed or diagnostic runs reported a failed collection. [128 input and trace hashes](hashes-128) · [256 input and trace hashes](hashes-256)

## Reproduction on limb

From the Nervous root at revision `06250a32d95173af7006f9937774a95d9a5c4ef9` with the benchmark studies present, use a new scratch directory.

```rc
root=`{pwd}
parent=$root/bench/runs/hill-climbing
study=$parent/visited/sizes
mkdir /tmp/nervous/hill-size-replay && cd /tmp/nervous/hill-size-replay
rc $parent/visited/build.rc $root $parent $parent/visited || exit build
cmp modules.sha1 $parent/visited/modules.sha1 || exit changed-modules
for(n in 128 256 64){
    rc $study/series.rc $n $study || exit benchmark
    cp size-$n/trials trials-$n && cp size-$n/hashes hashes-$n || exit results
}
```

To recompute the tables, copy `trials-*`, `hashes-*` and `audit.py` into one directory on a Python 3 host and run `python3 audit.py`. [Runner](series.rc) · [Input generator](fixture.awk)
