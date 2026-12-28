# Experimental persistent hash map on ARM64

The HAMT kept its construction advantage after removal of the 128-key
collision ceiling. On 4,096 ascending inserts it beat AVL by 4.72x on
macOS and 4.83x on limb. The largest increase in median time versus the
original HAMT was 3.1% on limb for mixed keys. Repeated traversal still
favours AVL on limb.

These measurements used the prototype with the separate JIT changes for
AVL rebuilds, tuple construction and term comparisons. The AVL control
can differ on a checkout without those changes. Reruns use the integrated
[hashmap module](../../../lib/hashmap.nv) under the benchmark's original
module name in a disposable tree. The local hamt.h, hamt.nv and
[hamt.diff](hamt.diff) record the original experiment. Do not apply
the historical diff to the integrated tree.

## Results

Warm medians in milliseconds. [Full data summary](summary.tsv) includes win
counts, relative times and collections. OTP uses its default unordered fold.

| Workload | Mac AVL | Mac HAMT | limb AVL | limb HAMT | Mac OTP 29 |
|---|---:|---:|---:|---:|---:|
| Ascending insert | 2.672 | 0.566 | 4.855 | 1.005 | 0.612 |
| Descending insert | 2.746 | 0.586 | 4.713 | 1.014 | 0.633 |
| Spread integer insert | 2.425 | 0.747 | 4.276 | 1.393 | 0.625 |
| Build and sum once | 2.702 | 0.608 | 4.924 | 1.122 | 0.759 |
| Mixed keys, replace all, sum | 5.753 | 1.372 | 9.438 | 2.735 | 1.615 |
| Retain old version and replace | 2.477 | 0.578 | 3.936 | 1.166 | 0.620 |
| Build and sum 256 times | 13.201 | 12.685 | 20.474 | 24.013 | 22.068 |

The Mac HAMT beat OTP in 29 of 36 rounds for ascending inserts and
34 for mixed keys. Integers 1 through 4096 distribute perfectly over
three 4-bit levels. The [spread control](spread.nv) distributes the
same number of distinct keys across 32 bits. There the HAMT took
1.19x OTP time on macOS and 2.23x on limb. On limb the HAMT took
17.3% longer than AVL for the 256-fold case. Its 1,048,576 callbacks
produced 6,444,023,808 on every trial.

## Cost of hardening

Same bytecode on the original and hardened executors, interleaved with
the other controls. Times below are warm medians in milliseconds. Changes
use the unrounded medians. Positive percentages mean more elapsed time.

| Task | Mac old | Mac new | Change | limb old | limb new | Change |
|---|---:|---:|---:|---:|---:|---:|
| Ascending | 0.569 | 0.566 | -0.4% | 0.980 | 1.005 | +2.5% |
| Descending | 0.593 | 0.586 | -1.3% | 1.015 | 1.014 | -0.1% |
| Spread | 0.751 | 0.747 | -0.5% | 1.381 | 1.393 | +0.8% |
| One fold | 0.616 | 0.608 | -1.3% | 1.111 | 1.122 | +1.0% |
| Mixed | 1.382 | 1.372 | -0.8% | 2.654 | 2.735 | +3.1% |
| Retained version | 0.569 | 0.578 | +1.7% | 1.163 | 1.166 | +0.2% |
| 256 folds | 12.764 | 12.685 | -0.6% | 24.508 | 24.013 | -2.0% |

The original HAMT was faster on limb in 26 of 36 mixed rounds. The
median paired increase was 2.6%. This case inserts 4,096 integer and
tuple keys, replaces all values and folds the result. Charging for atom
bytes raises its reduction count from 447,869 to 448,398. All other
reduction counts and all seven GC counts stayed the same between HAMTs.
Treat small timing differences with caution. These seven workloads
measure ordinary operations. Collision stress runs are correctness
checks outside the timing comparison.

Gap closed is (AVL time - HAMT time) / (AVL time - OTP time). Values above
100% mean the HAMT median was lower than OTP's. This comparison includes
the new native primitives, compiler forwarding and JIT support. It does
not isolate the effect of tree shape alone.

## How it works

[hamt.nv](hamt.nv) exposes new, size, is_empty, get with or without a default,
has, put, remove and fold. The [runtime helper](hamt.h) uses a 16-way trie
with a bitmap and densely packed children. A branch is a tuple containing
the entry count, bitmap and child terms. A leaf is a key/value pair.
Insert, replace and delete copy the affected path, sharing untouched
subtrees. The walk computes exact space before one managed allocation.
A collection discards all temporary addresses and repeats the lookup from
rooted registers. Traversal visits and copied words are charged through the
executor's work counter. Ordinary tuple tracing and message copying suffice.

The private compiler recognizes a wrapper only when a single unguarded
clause forwards distinct arguments unchanged and in order to an intrinsic.
The fold stays in Nervous. The JIT guards the tuple tag and index type and
checks the index against the tuple length before reading. Negative and
out-of-range indices return the same end sentinel as the interpreter.

## Hashing and collisions

Each level consumes four bits of a deterministic 32-bit hash. The
integer routing and short atom/tuple combination are unchanged. The
hash now covers all bytes of atoms and binaries, including binary
zeroes. A final mix spreads changes deep inside a binary across the
first branch. Hashing charges a visit per eight bytes, rounded up.
List spines are iterative. Each key hash has a 65,536-term expansion
budget to bound traversal of shared structures. If reached, the
unvisited suffix contributes no further detail. Exact comparison
still distinguishes the keys. Normal term-depth, work and heap limits
apply. The hash is deterministic and unkeyed.

After all eight levels, distinct keys with identical hashes share a
persistent AVL tree. Each internal fork stores its height, maximum key
and two children. The left child's maximum separates the subtrees.
Lookups and edits take logarithmically many key comparisons. Insertion
and deletion rebalance a copied path. Two keys shrink to a single pair
on deletion and the last removal prunes the ordinary trie. Forks and
branches put children in the same slots so fold needs only one walk.
The scratch plan covers 96 levels, more than an AVL tree with a
61-bit entry count can reach. The 128-entry flat bucket is gone.

Use maps for sorted iteration. Hash order is unspecified. See the [public API](../../../docs/collections.md#unordered-hash-maps)
and [retained heap comparison](../hamt-retention/README.md).

## Checks

[check.nv](check.nv) exercises the interpreter and JIT on both hosts.

- A former failure now returns 129. A second case inserts and probes
  4,096 equal-length binaries with a common 1,024-byte prefix and
  identical eight-byte trailer. Another uses 512 tuples containing
  the same 256-element list. Both fill all 16 root slots. The tests
  also check misses, replacement, deletion, folds and old versions.
- 4,096 distinct integer keys deliberately share one complete hash.
  Ordered and permuted insertions and deletions check height, ordering,
  balance, subtree maxima and the return to an empty map. The original
  executor returned `system_limit` on this test and both prefix cases
  (the 129-key reproducer and the combined long-prefix test).
- Forced GC on a 256-key collision tree includes actor transfer and
  edits with structured keys. Each host recorded 7,132 collections.
  A separate forced-GC run compared 8,192 seeded operations with AVL
  and checked earlier versions after 537,045 moving collections.
- Other tests cover peer progress, signed zero, mixed and boxed keys,
  malformed branches and forks, bounds and accounting. On limb, a
  512-entry case passed at 25,000 heap words and failed cleanly at
  500. Hashing a 1,024-byte key with `-w 64` raised `system_limit`.
- The regular JIT checks passed on both hosts (201 on limb). The Mac
  HAMT cases also passed with AddressSanitizer and UndefinedBehaviorSanitizer
  and leak detection disabled.

## Reproduce

From the Nervous root on limb, run the interpreter/JIT comparisons in a
private tree. The script removes its scratch directory on success.

```rc
rc bench/map-build/hamt/run.rc
```

For a cross-host run use a Mac copy of this directory, the same package
on limb, the existing 9vz bridge, Plan9port, hosted port patches 01 to 03,
the hosted smoke fixtures, Clang, Python 3 and Erlang. Choose a new output
directory each time.

```sh
sh run.sh /private/tmp/nervous-hamt-measurement
```

The wrapper creates the guest copy, compiles the saved images on
limb, tests both executors and verifies the bytecode hashes before timing.
It removes the guest build after the comparison. The optional extended
checks in the prepared private 9front tree are mk jit-check and
`./nervous-jit -p 1 -s -G -X ../images/check.nvb random`.

Both runs used this Apple M5, native macOS with Clang, 9front/arm64 with
7c under 9vz, and native macOS Erlang/OTP 29 JIT with +S 1:1. Each used one
scheduler. Nervous ran with a 1,000-reduction quantum, loop and AVL JIT
enabled and GC stress and offload disabled. The AVL bytecode matches the
previous ARM64 comparison. The HAMT uses the same measured function bodies
with the map module changed. The separate cursor entry is omitted on HAMT.

The comparison here adds the pre-hardening executor as a third Nervous
control. Two sets of 18 rounds rotated platform, task and implementation
order using the same executables. The eight timed images match the
original prototype byte for byte. Timers include construction and
callbacks, exclude executable startup and image loading, and include
root spawn in Nervous. OTP starts inside a fresh monitored actor. Of
five fresh actors per case, the first is recorded as cold. Medians
use the other 144 observations across 36 rounds. Win counts compare
within-round warm medians. No outliers were removed. All 8,820 answers
were checked. Dispatch, reduction and GC counts agreed across platforms
for each Nervous variant and workload.

The ordinary wrapper above compares the integrated module with AVL and
OTP. The Mac record in `bench/map-build/hamt-hardened` also includes the
pre-hardening helper, comparison harness, timing logs and checks.
To verify the three-way Nervous comparison offline from that directory

```sh
python3 compare.py --verify raw 18
python3 compare.py --verify rerun/raw 18
python3 combine.py raw rerun/raw
python3 change.py raw rerun/raw
```
