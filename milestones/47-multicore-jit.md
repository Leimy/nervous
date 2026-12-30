# M47. Shared JIT code on 9front ARM64 and AMD64

[Opt in](../tools/jit/README.md#multicore-on-9front) with a separate
`mk jit` build. ARM64 requires the upstream segflush fix. AMD64 keeps
a leading page for older kernels. Normal builds, saved bytecode and
the 1,000-reduction quantum are unchanged.

## Publication and ownership

- Before scheduler processes fork, pin the executable segment.
  Reserve 96 KiB on ARM64 or 388 KiB including the leading page on AMD64.
  All RFMEM siblings need the mapping. Each enabled compiler holds a
  reference until after the machine joins. This also covers a failed
  first publication. Failure to initialize leaves that compiler off.
- The AVL compiler checks verified templates before the fork and
  publishes up to eight. Check descents to tell whether a site ran.
- Each scheduler counts loop visits privately. After 64 visits it may
  claim the compiler with a nonblocking compare-and-swap. A loser runs
  bytecode. The owner rechecks the per-function state, appends to the
  arena under the existing admission limits, flushes instructions and
  atomically publishes ready or rejected. Readers check that word
  before using a site. Published text, site metadata and probe masks
  remain immutable during dispatch.
- Callback samples encode function and register identity. A guarded
  call gets captures from the current actor. Only the executing scheduler
  owns its snapshot, live registers and allocation window. GC and yields
  see ordinary committed VM state. No code retains a heap address.
- A retry follows the actor's PC and frames. The previous scheduler
  index on the actor is diagnostic only. Its change counts a migration
  between committed native batches, even if other dispatches intervened.
  Each scheduler writes its own counters, aggregated after join.

The shared subset starts at recur backedges and includes allocating
hash map updates and guarded callbacks. Cross-block calls, pair promotion,
adaptive selection and recursive return compilation still use the
single-scheduler path. An unsupported backend or missing
`nervous_multijit=1` preserves multicore interpreter fallback.

## Two guarded callbacks per shared loop

The first block remains immutable. A scheduler counts repeated misses
for another function in the same retained register. At the usual
64-visit threshold it can claim the compiler without waiting. The
winner rechecks the publication word, compiles a separate block and
publishes the second pointer with an atomic state change. The new block
has its own guard, stack requirement and optional allocating update exit.
The compiler uses the same arena and attempt budget. A failed attempt
closes the second slot for the lifetime of this image. A third target
uses bytecode. Both blocks live until the schedulers join.

The [two- and four-scheduler checks](../tests/jit/multicore.rc) compare
the interpreter with one and two targets, change captured data and
reverse which callback warms up first. They also cover an unsupported
second target, an uncached third target, offloaded collection, GC stress
and heap limits. The [launcher guide](../tools/jit/README.md#multicore-on-9front)
describes the controls. [Mixed ARM64 workloads](../bench/runs/m47-callbacks/README.md)
compare opposite warmup orders and natural starts with a progress watchdog.

## Acceptance on limb

From a clean build, `mk tests` and `rc tests/run.rc` passed 598 checks.
`mk jit-check` passed 240. The [multicore driver](../tests/jit/multicore.rc)
checks two and four schedulers. Sixteen actors share one fold site with
different captured data and callback targets. Each verifies old and
updated hash maps and an AVL traversal. The test also covers offloaded GC,
a runnable peer, GC stress, finite heap and work limits, and disabled JIT.

The [grant oracle](../tests/jit/grants.c) alternates two scheduler
contexts between slices and compares PCs, live frames, work and
reductions with the interpreter. It saw 489 moving collections, 187
overlapping pauses, 160 tiny retries and 95 migrated native resumes.
This is deterministic. Separately, [timed runs](../bench/runs/m47-multicore/README.md)
recorded 1,901 migrated resumes with actual scheduler processes.
Every enabled multicore block committed batches on every scheduler.

## AMD64 acceptance on zombie

The AMD64 backend now attaches the same arena for a pre-fork pin and
for lazy single-scheduler use. It retains the page-aligned flush and
64-byte block alignment. It uses the existing shared backedge compiler.
Native call linking remains off on AMD64.

With two guarded callbacks, a clean 6c build passed 598 regression
checks and 239 JIT checks on zombie. Limb passed 255 JIT checks.
The [AMD64 mixed workloads](../bench/runs/m47-callbacks/amd64/README.md)
show 6.81x the map-first throughput on the regular scheduler. Both orders
ran at about 98.80% native coverage. Placement is unchanged.

The arena
test forces attach and first-flush failures and verifies that neither
compiler can release the other's mapping. Each compiler also ran
alone on the same image at two and four schedulers. The AMD64 migration
oracle recorded 489 collections, 187 overlapping pauses and 160 tiny
retries and required migrated native resumes.

[Watchdog-protected results](../bench/runs/m47-zombie/shared/README.md)
compare the same bytecode and reduction accounting at one, two and
four schedulers. For the earlier interpreter control and CPU placement
study see [the pre-AMD64 baseline](../bench/runs/m47-zombie/README.md)
and [semaphore dispatch](../bench/runs/m47-semwake-cpu/README.md).
