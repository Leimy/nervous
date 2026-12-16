# Resume work on Nervous

The checkout on limb (9front/arm64) is `/usr/dave/work/nervous`. M35 covers the experimental ARM64 and AMD64 JIT backends. [Milestone and task ledger](STATUS.md)

## Last acceptance

- **M38 complete.** [Irregular calls on limb](bench/runs/m38-irregular-child/README.md) passed answer, accounting, GC and peer checks. Leave child resumption opt-in. The heavy shuffled workload gained 34.34% throughput over 24 jobs, but its last four jobs used a compiled chain with zero child saves.

- **M38 resumable children.** The ordinary and JIT-enabled suites and `mk jit-check` passed on both hosts. On limb use [the two switches](tools/jit/README.md#resumable-child-calls) and check for 616 first-iteration grants and a reply from `child_fair`. Zombie should report zero child saves. [Measurements and rerun commands](bench/runs/m38-child/README.md)

- **M38 shared code arena, limb and zombie.** The [loop and AVL compilers](tools/jit/README.md#shared-code-arena) now share a single segment on both architectures. Both hosts passed ordinary and JIT-enabled suites and `mk jit-check`. With M39 look for eight reserved lookups, eight lifetimes and successful `loops_first` and `avl_first` checks. [Forest timings and rerun commands](bench/runs/m38-arena6/README.md)

- **M38 native continuation, limb and zombie.** Both full suites and `mk jit-check` passed on each host. On limb check for 624 scheduled leaf pauses and a peer reply from `through_fair`. On zombie expect zero direct calls and productive frame entries. [Results and rerun commands](bench/runs/m38-continuation/README.md)

- **M38 collector, limb and zombie.** The shared collector includes managed heap growth and direct copies of validated three-word objects. Both hosts passed the full ordinary and JIT-enabled suites and `mk jit-check`. Run `mk tests && rc tests/memory/run.rc` for focused coverage. [Integration and validation](milestones/38-native-execution.md#three-word-forwarding)

- **M37, zombie.** The full suite and JIT checks passed. Forced direct calls still used AMD64 frame transitions. [Cold and warm results](bench/runs/m37-amd64/README.md)

- **M37, limb.** The [ARM64 direct-call path](tools/jit/README.md#direct-calls-on-arm64) is integrated into the opt-in loop JIT. The full suite and `mk jit-check` passed. Check `stats: JIT direct` on `through_fair` and Forest Part One. [Matched results and commands](bench/runs/m37-integrated/README.md)

- **M36, limb and zombie.** The opt-in JIT handles native constructors and hot calls with real VM frames. Check `through_fair` for a peer reply and positive JIT frame counters, and Sonar for native tail entries. [Call measurements](bench/runs/jit-frames/README.md) Run `mk jit-check` and look for positive JIT heap words in `heap_fair` with one scheduler. The `arm_fair` test exercises a third match arm and the pre-call checkpoint. [Forest profile and results](bench/runs/jit-match/README.md). Zombie passed the full suite and 221,648 grant boundaries. [AMD64 checks and timings](bench/runs/m36-amd64/README.md) [Scope and checks](milestones/36-native-allocation.md) · [Performance](bench/runs/jit-allocation/README.md)

- **Grid input, limb and zombie.** Recompile saved modules to use the local bulk cursor in `bytegrid.read`. Run the puzzle fixtures for shape errors, split CRLF and wide rows. [Measurements and reproduction](bench/runs/grid-bulk/README.md)

- **M35, limb and zombie.** Run `mk jit-check` on AMD64 or a fixed ARM64 kernel. Scheduled loops can resume after a budget exit and inline short integer comparisons. Both suites and the interleaved GC and grant checks passed. The float regression now requires an exact VM fault and checks that a monitored child can overflow without taking down its parent. [Scope and results](milestones/35-arm64-loop-jit.md)

- **M34, limb and zombie.** Zombie restarts the counter locally after VM death. Limb resumes the write whose reply was lost. The value remains 1. A corrupt journal exhausts the restart budget. [Commands and acceptance](milestones/34-local-service-restart.md)

- **Opt-in native loops, limb (arm64).** Build selected source or saved modules into `nervous-native`. Forest now resumes budget-limited pairs on the next slice. All 865,270 pairs ran natively on limb in 22.12 ms with exact reduction accounting. The regression covers a competing actor, a moving GC between slices and one-reduction grants. [Matched timings](bench/runs/native-loops/budget-resume/README.md) [Build and regression commands](tools/native/README.md)

- **M33, limb (arm64) and zombie (amd64).** Both native regression suites passed. The LAN regression verified reconnect from one running actor, rejection of retired keys, and shutdown of the per-connection workers behind a persistent listener. [Acceptance and reproduction](milestones/33-authenticated-streams.md) · [Listener manual](man/1/nvssh-accept)

- **M32, limb and zombie.** Each host verified a 10,000-element list sent to another local actor with forced collection. The regression covers order, scheduler progress, nesting and work limits. [M32 record and focused command](milestones/32-lists.md)

- **Day 4, limb (arm64).** The puzzle suite passed. Perilous Pier returned 16 for each published sample from source and saved bytecode. A four-line fixture returned 4 for independent lines and 2 for the joined barcode. [Example and commands](examples/README.md#2026-day-4--perilous-pier) · [Puzzle driver](tests/puzzles/run.rc)
- **M31, limb (arm64) and zombie (amd64).** Both native suites passed for the grid change and Foggy Forest. Both hosts ran the same traversal with flat and row-map storage. [Acceptance and benchmark evidence](milestones/31-grid-collections.md)

## Reproduce on limb

From the checkout, run the relevant commands in rc. The puzzle driver takes an absolute project root and creates a fresh results directory. Remove that directory after success, or keep it to inspect a failure.

```rc
cd /usr/dave/work/nervous
mk nervous && rc tests/puzzles/run.rc /usr/dave/work/nervous /tmp/nervous-puzzles-$pid && rm -r /tmp/nervous-puzzles-$pid
```

For the full ordinary suite run `mk tests && rc tests/run.rc`. For a runtime change, `rc tests/checkpoint.rc` builds the tree, runs the ordinary, forced inline-GC and forced offload-GC suites, and saves benchmark logs. Zombie queue jobs run the submitted revision. [Test guide](tests/README.md) · [Queue and worker setup](milestones/29-build-queue.md)

## Open work

[M39 native path selection](milestones/39-native-path-selection.md) is underway. The [scratch selector on limb](bench/runs/m39-choice/README.md) reduced the warm heavy job from 483.10 to 355.85 us with child resumption on. [Two actors](bench/runs/m39-actors/README.md) lost 28% and 30% throughput sharing selection history with resumption off. The [bounded cache](bench/runs/m39-cache/README.md) recovered most of that loss on limb. The [five-entry prototype](bench/runs/m39-thrash/README.md) recovered 24% throughput on rotating long calls and limits failed allocation retries. The [arena experiment](bench/runs/m39-capacity/README.md) filled all 16 loop sites at 7,680 bytes. With [byte-based admission](bench/runs/m39-admit/README.md), the late loop gained 6.65x on limb. The [AMD64 replay](bench/runs/m39-admit/amd64/README.md) passed both suites and JIT checks on zombie. Next measure selector overhead on unrelated loops. Keep the runtime defaults unchanged.

Investigate the [M37](milestones/37-native-function-calls.md) AMD64 cold slowdown of roughly 1% on Forest and 0.6% on mixed spans. Consider limiting repeated speculation on long helpers before widening eligibility.

Direct TCP node sessions assume trusted peers. Use the M33 SSH endpoint for authenticated connections. Forwarding arbitrary PIDs, idle admission and sender assistance remain open. [Distribution](docs/distribution.md) · [Tasks](STATUS.md#task-ledger) · [Performance work](bench/README.md#current-performance-work)
