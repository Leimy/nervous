# What is left after JIT compilation of recursive rebuilds?

On limb (9front ARM64), the same 4,096 ascending integer inserts as
[rebuild](../rebuild/) took 5.322 ms and 5.262 ms in two independent
sweeps. The earlier benchmark was 5.55 ms. All three use the same
optimization. The difference between runs is run-to-run variation.

## Time per warm build

These exclusive estimates use the first sweep in results.txt. Times
include the bytecode instruction, its runtime work and dispatch.

| Work | ms |
| --- | ---: |
| maps.balance decisions including height checks | 0.569 |
| maps.rotate_left excluding node construction | 0.176 |
| maps.node, all callers, including its tuple helper | 1.188 |
| Interpreted maps.put and put helpers | 0.887 |
| Native paths including entry, commit and fallback checks | 1.083 |
| Collection including spawn setup | 0.644 |
| Remaining VM work, driver, outer loop and other allocation | 0.775 |

The 12,261 balance decisions led to 4,083 left rotations. Of 16,344
maps.node calls, 8,166 rebuilt nodes for rotations. Charging those to
rotations gives 0.788 ms inclusive. All balancing and node construction
together took about 1.93 ms (36%). The second sweep gave 1.99 ms.

The interpreter's raw tuple helpers accounted for 0.148 ms across all
callers. Of this, 0.111 ms belongs to maps.node (5,268 of 221,112
non-GC samples, scaled by 4.6783 ms). The tuple opcode around that
helper adds 0.178 ms in maps.node. Its 65,376 height and size calls
account for another 0.318 ms, and returns for 0.181 ms. Generated
header and field stores took roughly 0.11 ms inside native execution,
measured separately. These costs overlap the table. Heap growth during
execution totaled 403,513 words across slices, about 3.08 MiB allocated
cumulatively. The collector ran 16 times plus a tiny spawn compaction.
The corresponding repeat GC median was 0.635 ms.

The next ascending-insert experiment should compile small tuple-producing
helpers through checked accessors, conditional arithmetic and one tuple
return. Cover both ordinary calls and four-register tail entries. The
1.19 ms is the whole cost of maps.node, only part of which can be saved.

For the mixed workload (4,096 permuted integer and tuple keys, second
update pass and one fold), interpreted maps.put alone took 5.02 of
13.16 ms, repeated at 5.03 of 13.22 ms. Of 51,859 interpreted term
comparisons, 49,193 involved a tuple. For these keys the priority is
keeping the descent native across a general term comparison. The replace
control (1,024 keys, four update passes, two folds) took 3.95 and
3.92 ms, with about 0.49 ms in interpreted maps.put.

## Reproduce

Run at the project root on a multicore ARM64 9front guest with the
segflush fix and the recursive rebuild changes present.

    rc bench/map-build/rebuild-profile/run.rc

The recorded sweeps predate standalone tuple compilation. The updated
probes follow the source layout after the hashmap integration. A rerun
on limb reproduced the recorded call, tuple, control flow and key counts
for all three workloads. The driver sets nervous_tuplejit=0 and
nervous_termjit=0 to measure the same control. See the matched results
for [tuple helpers](../rebuild/README.md#small-tuple-helpers-on-limb)
and [structured keys](../rebuild/README.md#structured-keys-on-limb).

The runner builds and instruments a private snapshot under /tmp/nervous.
It checks SHA-256 of line-sensitive sources and saved bytecode against
source and images. Recheck every injection site before adapting to
other revisions. A successful run removes its workspace. A failure
reports the private path.

One scheduler, 1,000 reductions per slice, loop and AVL JIT enabled,
direct calls and rebuild enabled, child resumption, GC offload and
stress disabled. Use the same driver as rebuild, timed from root spawn
through machine completion. Rotate eight modes for 16 blocks, dropping
the first of nine tasks in each process (128 warm tasks per mode).
Mixed and replace use four modes for eight blocks. The runner checks
answers, work counters and native activity. Each ascending trial had
3,878,030 reductions, 3,889 dispatches and 16 reported collections.

## Reading results.txt and repeat.txt

- runner measures uninstrumented time. timer wraps nvexeccollect with
  fastticks. census counts transitions and constructors separately.
- sample publishes instruction and phase markers. A second 9front
  process samples them at two jittered rates and saves positions for
  offline decoding. It never reads a moving heap. zero counts tasks
  without usable samples. Sampling raised the ascending median by
  11.6% and 8.9%. Scale pooled non-GC shares by runner minus timer GC.
  Use the per-task medians to check for long pauses on one marker.
  These estimates include probe effects and waiting on the host.
- light reduces marker traffic to frame transitions. detail splits
  generated return execution (code) out of up. writes brackets the
  generated stores (fill), with empty measuring an empty bracket.
  idle denotes time outside marked execution, including scheduling.
  The rows below other are subsets of the preceding phases.
- After trial index, timer gives collection count, ns, summed heap
  words before and after GC, allocated words and spawn GC ns. calls
  counts observed entries and accessor use. tuples counts interpreter
  tuple operations by arity. flow gives rotation node calls, native
  tail transfers, native leaves, four-register transfers, native tuple
  returns and native descents. keys counts interpreted comparison
  operands by tag (small/small, small/other, other/small, other/other).
- put samples is a separate instruction census with 48 warm tasks.
  The first number is non-GC samples, followed by base test, leaf,
  unpack, term comparison, integer tests, calls, replacement, argument
  moves and suffix. tuple samples gives non-GC samples in sample mode,
  raw six-field construction in maps.node, other six-field construction
  and the rotation subset of the maps.node count.
