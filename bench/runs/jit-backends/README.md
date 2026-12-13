# M35 loop JIT on two architectures

Each row compares the same executable and saved bytecode on one host.
One scheduler, AVL off, one warmup pair followed by 16 measured pairs,
alternating which mode starts. Times are medians in milliseconds around
`nvmachinerun`, including input, grid building, compilation and execution.
The speedup is the ratio of the two medians. The loop JIT won every
measured pair. There is no AMD64 Erlang measurement.

| Host | Job | Off | On | Speedup |
|---|---|---:|---:|---:|
| limb ARM64 | Forest main | 13.200 | 2.512 | 5.26x |
| limb ARM64 | Forest part2 | 123.928 | 6.550 | 18.92x |
| limb ARM64 | Sonar | 53.961 | 2.633 | 20.50x |
| zombie AMD64 | Forest main | 30.807 | 6.264 | 4.92x |
| zombie AMD64 | Forest part2 | 288.679 | 16.585 | 17.41x |
| zombie AMD64 | Sonar | 128.659 | 6.310 | 20.39x |

| Job | Answer | Total reductions | Native reductions when on | Pauses and resumes |
|---|---|---:|---:|---:|
| Forest main | 327 | 2015493 | 1758066 | 1561 |
| Forest part2 | 1242 | 34194560 | 33987904 | 34787 |
| Sonar | 262144, 264192 | 17279517 | 17166240 | 17303 |

Both machines used the same two images compiled on limb and the same
private Forest input (SHA1 175c67530eaec99dc01a07505d768d4e6a7bfb01).
The test checks the answers, reductions, native activity and balanced
resumption. The log columns are round, job, loop switch, ns, dispatches,
total reductions, collections, sites, batches, native reductions, pauses
and resumes. Round zero is the warmup.

- [limb samples](limb.tsv)
- [zombie samples](zombie.tsv)

## Repeat

From the project root, prepare a new scratch directory with the private
Forest input and the two images. Copy these same files to the second host.
The script creates a temporary source copy inside the scratch directory,
instruments its launcher and writes the samples to `run/trials`.
The ARM64 kernel must include the segflush fix described in the
[JIT guide](../../../tools/jit/README.md).

```rc
mk
d=/tmp/nervous-jit-times-$pid
mkdir $d
cp input $d/input
./nervous -L lib -c examples/foggy_forest.nv >$d/forest.nvb
./nervous -c bench/sonar-list.nv >$d/sonar.nvb
rc bench/runs/jit-backends/series.rc $d
```
