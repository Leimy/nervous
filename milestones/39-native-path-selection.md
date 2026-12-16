# M39 Native path selection

Complete on limb and zombie. The opt-in ARM64 JIT now chooses
between compatible direct loops and compiled call chains. The shared
ARM64 and AMD64 arenas admit code by size. The regular interpreter,
1,000-reduction quantum and opt-in child saving keep their existing
defaults. [Run the JIT](../tools/jit/README.md#adaptive-path-selection)
or [repeat the integrated comparison](../bench/runs/m39-integrated/README.md).

## First experiment on limb

M38 found that the JIT could slow down a hot function by replacing a
direct loop with a compiled call chain. A same-executable comparison
reproduced it on ARM64. With child resumption enabled the heavy search
took 483.10 us on the chain and 358.34 us on the direct loop. Automatic
selection took 355.85 us. With resumption disabled the chain won.

The first selector
uses verified entry layout, a child restart map and observed progress.
There is no source-name test or timing in the selector.

## Sharing selection history

Two actors calling the same function on limb
lost 28% and 30% throughput with shared history compared with separate
histories at 16 and 128 samples, with child resumption off. In the
4 / 128 pair the long actor's runnable p99 rose from 1.042 to 1.708 us.
With resumption on, both kept the direct loop and the changes stayed
within 0.6% for throughput and one tick for p99. The two-slot control
is specific to this experiment. This motivated actor-local history.

## Bounded history on limb

A two-entry cache allocated on
the first adaptive choice raised throughput by 38% and 42% for the
16 and 128 sample actors. Peer p99 held or improved. The executor
remained 400 bytes on limb. Each cache requested 16 bytes. All
allocations were released, including across 1,016 slot reuses.
The prototype passed both JIT-enabled suites, JIT checks, allocation
failure and eviction tests.

## Rotation and pressure on limb

The rotation benchmark found
that two slots lost the learned preference on every call with three
to five functions in strict rotation. Five slots improved long-call
throughput by 24% and used the same measured allocator space across
1,025 actors. A sixth slot helped six-way rotation but raised the
typical usable allocation from 40 to 72 bytes on limb.

We chose five entries. Retrying after 1, 2, 4, 8 and
then every 16 adaptive calls cut 257 failed attempts to 20. Both
JIT-enabled suites and the slice checks passed. The frequency of these rotations in applications is unknown.

## Executable capacity on limb

The capacity experiment
filled 16 loop sites at 7,680 of 98,304 bytes. Six alternatives used
3,072 bytes. M38 already retained the same blocks on this fixture.
One more site admitted an independent hot loop and raised its
throughput 6.65x. Earlier code stayed live. With the site limit lifted
in scratch, real byte pressure appeared at 97,920 bytes in a separate
test.

## Byte-based admission

[The integrated change](../bench/runs/m39-admit/README.md) replaces
the count limit in both opt-in backends. The executable reservations
are unchanged. Protect all eight AVL lookups and charge at most 512
attempts for loop headers, chains and return continuations combined.
On limb the late loop gained 6.65x, or 6.75x with the scratch
five-entry selector. The full JIT-enabled suite and JIT checks passed.
The placement of the last few blocks still matters at exhaustion.

## AMD64 verification

The [6c replay on zombie](../bench/runs/m39-admit/amd64/README.md)
passed both full suites and JIT checks. The backend test filled loop
space and published all eight reserved lookups. The selector build kept
AMD64 frame transitions. Its results are a fallback control.

## Budget-aware selection

A 64-call delay after a single failed attempt hurt short helpers in
rotation. A miss near the end of a turn could steer the next 64 calls
away from the faster path. Even an immediate exit before enough heap
space was available counted as a miss. A first cutoff at 500 remaining
reductions fixed short jobs but increased runnable peer p99 at 48
readings. The integrated cutoff is 250. A direct commit or a saved
child always counts. An ordinary exit with unchanged fuel gets no
vote. No new scheduler or bytecode state is required.

Each actor allocates its five entries on demand. A failure falls back
to the chain with bounded retries. An actor can only reorder entries
at a fresh call. When a compatible direct loop has shown progress
and can resume a child, the JIT can keep that loop alone instead of
spending another compilation attempt. Checked grid helpers keep their
existing fallback. AMD64 never links the direct edge.

## Acceptance

On limb the 12-reading five-report workload gained 97% throughput at
the default child setting. The 96-reading case lost 1.7% and its peer
p99 rose by two ticks. Mixed services gained 23% with child saving off
and 34% with it on. On zombie the repeat found small throughput losses
of 0.65% to 2.23% even with no adaptive caches. Their cause is open.

Both the ordinary and JIT-enabled regression suites and `mk jit-check`
passed on limb (7c) and zombie (6c). The [selector tests](../tests/jit/selector.c)
cover budget boundaries, late progress, independent choices, eviction,
retry after allocation failure, and interleaved short and long jobs
with moving collections. ARM64 exercised adaptive selection. AMD64
ran the same jobs with no actor history. [Measurements and remaining
tradeoffs](../bench/runs/m39-integrated/README.md).
