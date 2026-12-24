# M43 Collections

The first M43 library slice adds [general maps, sets and list operations](../docs/collections.md).
Run the [service directory example](../examples/service_counts.nv) on
9front from the project root.

```rc
mk nervous
./nervous -L lib -r examples/service_counts.nv main
```

It prints `[${'counter, 2}, ${'logger, 1}]`. Duplicate announcements
from one node occupy a single set entry. The example folds updates into a map of sets and
transforms the values into counts in name order.

## Design

[Maps](../lib/maps.nv) cache subtree height and size in a persistent
AVL tree. [Sets](../lib/sets.nv) reuse it. [List sorting](../lib/lists.nv)
uses a stable merge with tail-recursive linear walks. The shared
[comparison](../docs/decisions.md#d107---ordered-collections-and-exact-keys)
provides the ordering for all three modules. It preserves exact key equality across
collection, local messages and saved bytecode. The existing `intmap`
and its AVL JIT keep their specialized layout.

## Function values

[Named references and lexical closures](../docs/semantics.md#function-values)
let the [list module](../lib/lists.nv) implement map, filter and fold in
Nervous. Run `./nervous -L lib -r examples/callbacks.nv main` for `50`.

A function is a local term. A worker can take one as an argument or
receive one from a peer in the same image. The REPL retains the definitions
of prompts containing anonymous functions until a successful `:load`. It
recompiles these definitions without replaying their effects. Definitions
introduced at a later prompt are unavailable to an already running worker
whose older image lacks those sites. Reusing an old function after reload
faults `bad_function`. Remote RPC continues to use its existing wire types.

The [regression](../tests/process/functions.rc) compares reductions under
normal and forced GC, tests variable shadowing and nested captures,
and checks that a peer signaled by a callback runs before a 4,096-element
fold completes. Indirect recursion takes 20,000 steps on a 2,048-word
heap budget. A separate test retains 4,096 closures containing lists and
binaries through heap growth and checks failure under that same small limit.

## Validation

```rc
mk tests
root=`{pwd}
mkdir -p /tmp/nervous
rc tests/process/collections.rc $root /tmp/nervous/m43-check-$pid
rc tests/process/functions.rc $root /tmp/nervous/m43-functions-check-$pid
rc tests/process/iteration.rc $root /tmp/nervous/m43-iteration-$pid
rc tests/run.rc
mk jit-check
```

The [fixture](../tests/process/collections.nv) exercises mixed keys,
numeric boundaries, duplicate entries, persistent snapshots, set algebra,
list operations and a 4,096-element sort. It checks subtree size, height
and balance while removing 257 permuted keys. A second actor receives
a map containing PID and reference keys, updates its copy and sends it
back. The driver checks source, saved images, GC stress, scheduler
progress, traversal limits and invalid bytecode.

The [Mac checks](../tests/darwin/check.sh) use the same saved fixture.
The built-in atom table uses the low 32 bits of the atom ID on both
widths of `ulong`. Re-export the fixtures
with [save.rc](../tests/darwin/save.rc) before running the Mac tests.

## Results

On limb (9front/arm64), the full ordinary and JIT-enabled suites passed,
as did `mk jit-check`. On arm64 macOS the interpreter and JIT passed
the saved collection and function checks in optimized builds and under
ASan and UBSan. The function fixture's `main` used 1,152 reductions
with one normal collection and again with 195 forced collections.
[Bytecode](../docs/bytecode.md#function-values) · [D108](../docs/decisions.md#d108---function-values)

The first two ordinary runs stopped at counter cleanup. The counter
fixtures now allow up to 180 ms for their private `/srv` board to
disappear after shutdown. A deliberately open board still failed that
check and passed after release. This change affects only the tests.

## AMD64 verification

On zombie (9front/amd64), the first run of the M43 working tree hit
a fault in `nvtermatom` during the [atom round trip](../tests/memory/autotest.c).
Built-in IDs start at 2^32. When indexing the table with the difference
between the ID and that base, `6c` folded the subtraction into a scaled
address and lost the offset. The first built-in used index 4,294,967,296
instead of zero. Extracting the low word with `u32int` inside the built-in
case emits an explicit zero extension. Dynamic IDs use the original lookup.

After a clean rebuild, both the ordinary suite and the suite with
`nervous_loopjit=1` and `nervous_avljit=1` passed all 553 checks each.
`mk jit-check` passed all 123 checks. Limb and zombie produced byte-for-byte
identical saved programs for `callbacks.nv`, `collections.nv` and `functions.nv`.
These runs exercise the amd64 backend and interpreter fallback, including
indirect calls.

- The [function tests](../tests/process/functions.rc) covered captured
  values, messages between actors, 20,000 indirect tail calls and a
  4,096-element fold with a competing actor on one scheduler. The peer
  answered during the fold in both builds.
- With `-o 1` forcing off-process GC, `growth` returned 8,390,656 in
  369,752 reductions and eight moving collections in both builds. Forced GC
  raised the collection count for `main` from 1 to 195 while keeping the
  same 1,152 reductions. [Read the scheduler statistics](../docs/reductions.md).

The fix also passed the limb JIT checks and ordinary suite. A first
limb run stopped on a closed socket during the supervised TCP trickle
test. The unchanged rerun passed all 553 checks. The optimized and
sanitized macOS builds passed again with the explicit index.

## Iteration and queues

The iteration and queue APIs run entirely in Nervous. The [library guide](../docs/collections.md)
covers short-circuiting predicates, stable sorting and grouping by a computed
key, exact map updates, ordered map and set traversal, a double-ended FIFO
and a persistent min-priority queue with stable ties.

[Password Philosophy](../examples/password_philosophy.nv) folds lines
from a reader actor. [Warehouse](../examples/sprawling_warehouse.nv) folds a
bulk cursor. Both propagate parse errors immediately. Pausing returns the
source to resume from, including bytes already read past the boundary.
[Service counts](../examples/service_counts.nv) uses a set per service.

The [iteration fixture](../tests/process/iteration.nv) exercises callback
order and failure, actor and cursor resumption, moving collection, 4,096
alternating removals and stable priority order. [Performance and raw measurements](../bench/runs/m43-library/README.md)
cover the interpreter and the opt-in JIT on limb. The initial AMD64 and
macOS runs above predate this library work. The [follow-up on zombie](#amd64-callback-fallback)
includes it.

Both full suites on limb passed 554 checks each. `mk jit-check` passed
139 checks. No runtime, compiler, bytecode or JIT changes were needed.
Recompile saved images to use the new library operations.

## Callback execution

The [interpreter](../docs/bytecode.md#indirect-register-entry) can enter a
verified function with captures and arguments in registers. The opt-in
[loop JIT](../tools/jit/README.md#guarded-callbacks) can guard and
inline a stable, nonallocating leaf. Direct `callregs` helpers can use
the same emitter with their shorter original instruction charge.
Both optimizations work with the original library and saved bytecode.

[Executor tests](../tests/process/exectest.c) compare register entry with
traced tuple dispatch at quanta 1 through 16. They check stack growth,
an allocation retry with a shorter grant, moving roots, overlapping tail
arguments and a function that still reads X0. [JIT checks](../tests/jit/callbacks.rc)
cover capture changes, swapping functions during a loop, floating point,
integer widening and overflow, actor messages, peer progress, GC stress,
a heap cap and two schedulers. On limb both full suites passed 555 checks
each and `mk jit-check` passed 148. [Measurements and raw samples](../bench/runs/m43-calls/README.md)
compare five configurations on identical saved bytecode.

## AMD64 callback fallback

Zombie built the updated tree with `6c`. Both the ordinary suite and
the suite with loop and AVL compilation enabled passed all 555 checks.
All 132 AMD64 JIT checks passed. These runs cover the library additions,
the verified second entry and the interpreter fallback. At this point leaf
inlining was still disabled on AMD64. The named and capturing
folds took 43% and 42% less time in the interpreter. Under the JIT
each took 35% less than before. [Matched calls, line folds and
Warehouse on zombie](../bench/runs/m43-calls/amd64/README.md)

## AMD64 callback inlining

The shared leaf compiler emits the callback body inside the caller.
AMD64 already supported those operations. Its restriction on calls
between native blocks remains in effect. [Use the callback controls](../tools/jit/README.md#guarded-callbacks).

Both full suites passed 555 checks each on limb and zombie. The JIT
suites passed all 150 checks on ARM64 and all 134 on AMD64, including a two-capture
callback with a wide literal, a changed environment and an out-of-range
multiplier. The [matched run on zombie](../bench/runs/m43-calls/amd64-inline/README.md)
measured the named and capturing folds at 64 and 67 ms over 8,388,608
list elements, down from 1,473.5 and 1,528 ms with inlining disabled.
