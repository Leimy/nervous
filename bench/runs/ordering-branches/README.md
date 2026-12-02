# Branching directly on numeric order

The 7c-built VM on arm64 limb ran the 700,000-iteration arithmetic benchmark in 11 ms with an ordering branch. On the same VM, the earlier bytecode took 12 ms. A longer run makes the difference easier to resolve with the guest's millisecond timer.

| One scheduler on limb | Before | Updated VM, old module | Updated VM, recompiled module |
|---|---:|---:|---:|
| Arithmetic, 700,000 iterations | 12 ms | 12 ms | 11 ms |
| Arithmetic, 7,000,000 iterations | 131.5 ms | 122 ms | 114.5 ms |
| Ring, 10 actors and 20,000 laps | 81.5 ms | — | 80.5 ms |

Entries are medians of 24 blocks after warm-up. On the long loop, replacing only the module saved a median 6 ms within pairs, with 20 wins, three ties and one loss. The 122 to 114.5 ms difference between medians is 6.1%. Some of the full before/after improvement also occurs on the old module, so the whole 17 ms cannot be credited to the fused bytecode. The ring modules were byte-for-byte identical. The median paired ring difference was zero. [Raw guest trials](trials.tsv)

In the continuing `work` loop, `gt dst i n` followed by `testatom dst true target` becomes `testgt i n target`. This saves one interpreter dispatch per iteration and one temporary register. Each success costs two reductions, including across a scheduler yield. With either module, all short runs returned 1,400,000 in 7,000,102 reductions and 7,003 scheduler dispatches. All long runs returned 14,000,000 in 70,000,102 reductions and 70,003 dispatches. Neither arithmetic shape collected. Every ring run returned 200,000 in 4,240,290 reductions and 24,442 collections.

## Native Erlang comparison

The same Mac ran Erlang/OTP 29 with the JIT and one online scheduler. The median was 1.5975 ms for 700,000 iterations and 15.8985 ms for seven million. The updated Nervous guest took 6.9× and 7.2× as long respectively. Both workloads include spawning one worker and receiving its checked result. The platforms and execution engines differ. This comparison cannot isolate the OS, virtualization or C compiler contribution. The earlier single-object GCC experiment directly measured compiler choice on the same guest. [Native samples](erlang.tsv) · [Prior compiler experiment](../integer-dispatch/README.md#does-the-c-compiler-matter)

Compile the [Erlang fixture](../integer-dispatch/arithmetic.erl) with `erlc`. In a single `erl +S 1:1` VM, load the module before timing and call `timer:tc(arithmetic,run,[N])` for both iteration counts. Alternate their order in successive blocks, check that the result is `2*N`, and discard warm-up block zero.

## Reproduction

In a fresh guest scratch directory, save the previous VM as `baseline` and the updated VM as `work/nervous`. Compile `bench/cpubound.nv` with each binary's `-c` mode and save the symbolic output as `old.nvb` and `fused.nvb` respectively. Do the same for `examples/ring.nv` and compare the modules before saving their common bytecode as `oldring.nvb`. From that directory, run `rc /path/to/run.rc`. The script uses `ans` and `stats` as scratch files. Its stdout records one sample per line, beginning with warm-up block zero. Each six-block cycle uses every ordering of the three arithmetic variants. All runs use `-s -p 1 -X`, exclude startup and compilation, and check the answer. The baseline executable's text and initialized data matched a clean build of the pre-change source. [Guest runner](run.rc)

## Coverage

The frontend regression checks all four symbolic branch opcodes, exact mixed numeric ordering above 2⁵³, signed zero, left-to-right operand effects and invalid operands. The bytecode suite checks round trips and rejects an uninitialized operand. The resumable executor test splits each branch outcome across quanta and checks the reduction cost on failure. [Source fixture](../../../tests/frontend/comparison-if.nv) · [Quantum regression](../../../tests/process/exectest.c)

The full regression suite passed on arm64 limb in normal, inline-GC stress and off-process GC stress modes, and on amd64 zombie in normal mode.
