# M36 Native allocation and register calls

Allocation and calls passed on limb (9front ARM64) and zombie (9front AMD64).
The shared compiler uses
existing leaf operations. Bytecode, the object layout, the scheduler
quantum and both machine encoders are unchanged. See the [JIT guide](../tools/jit/README.md)
for switches and kernel prerequisites.

## Allocation and rollback

At the first constructor the compiler looks ahead at most 64 instructions
for the same loop's recur. It accepts moves, loads, supported arithmetic
and constructors. It sums all headers and fields, limiting the total to
511 words for the immediate byte offsets. Available registers can limit
the arity below 15. Calls and conditional paths after the constructor
stay outside this first implementation.

The scheduler still owns the heap. The executor supplies the next unused
word and the smaller of the free chunk space and the space allowed by
total heap pressure, including adopted messages. A single unsigned room
check precedes the first store. No collection or other call can occur
inside the leaf. A constructor writes its fields before overwriting its
destination. A cons checks the tail's list tag. An empty list consumes
one header word. Cons cells and two-element tuples consume three each.

Writes beyond the published heap top are provisional. A failed guard,
bad tail, overflow or insufficient grant can leave bytes there, but the
collector cannot see them and no live register points to them. A
successful backedge charges the path, advances the local cursor and
commits the live registers. On return the executor advances the actor's
heap counters by the committed word count before any safepoint. If the
next iteration needs more space, ordinary dispatch reaches the precise
reservation that needs collection. No native pointer is kept in a
continuation. Explicit heap limits and forced GC bypass this path.

## Verification

- `mk jit-check` matched 191,239 grant boundaries. The constructor tests
  compare the chunk top and heap count as well as frames, values, PC,
  reductions and fractional work. They cover tuple/list rebuilding,
  an interned atom and aliased empty-list destination, and a bad tail
  following a speculative tuple.
- Interleaved actors recorded 243 overlapping pauses, 523 collections
  while paused and 160 one-reduction retries. The peer in `heap_fair`
  must run before the builder polls its mailbox. One scheduler must
  report committed native words. A heap limit and two schedulers must
  report none. Off-process collection with `-o 1` retains native allocation.
  Forced GC with `-G` bypasses it and produced 51 collections in singleton.
- The ordinary regression suite ran with the JIT launcher and both
  switches enabled. The command-line tests use this launcher. Standalone
  C tests retain their normal objects.

[Before and after measurements](../bench/runs/jit-allocation/README.md)

## Register calls and caller continuations

The original bounded inliner remains available. The additional route
uses normal stack frames for calls with larger register sets. After
ordinary preflight and argument setup, the executor can enter the
standalone compiler at the first instruction after the unpack prologue.
The recurrence must target this exact PC and retain the same arity.
Frame growth and limits remain subject to the ordinary rules.

A tail replacement can enter a previously compiled loop after a checked
tuple unpack. Require an exact arity test followed by every field load
in order, a matching tuple header and a grant covering the prologue
with work left over. Charge the arity test and field loads. Keep the
original tuple in register zero on a failed first iteration. Refuse
loops that can publish a partial prefix, so a positive non-return
charge always includes a full recurrence that clears register zero.
The Sonar check requires native tail entry and the same answer and
total reductions as ordinary execution.

A compiled non-root return charges its exact path, hands the result to
the executor and stops using the child's register window. The executor
pops the frame and stores the result in the original destination. No
pointer to an older stack or heap is kept across a yield or collection.
The caller's saved PC identifies a possible continuation even if a tail
call replaced the original child. The continuation reads the real result
and retained registers. It can allocate using the same room check as
an ordinary loop. It publishes a new header only on a completed recur.
A successful continuation can enter the ordinary compiled parent loop
with the remaining grant. This second entry disables native return to
bound C stack use. A failed continuation resumes at the original return
PC with the result already installed.

The full limb regression suite passed with the JIT launcher and both
opt-in switches. The slice checks covered 243 overlapping pauses, 523
collections and 160 tiny retries. The limb checks compare 202,727 interpreter boundaries, including 5,040
for direct calls, 5,144 for tail replacement and 1,304 for a failing cons
after return. The three cases force collections in both caller and child
and compare heap usage, frame PCs, register values and fractional work.
The one-scheduler fairness fixture requires a waiting peer to reply,
including with off-process collection. Forced GC, a heap limit and
multiple schedulers require fallback.

[Before and after timings, counters and Erlang controls](../bench/runs/jit-frames/README.md)

## Checked matches across arms and calls

A loop can keep the byte returned by a verified flat grid read through
up to eight projections of the same tagged pair. The compiler checks the
arity, tag, field positions and destinations in each arm. A failed test
takes its own copy of the register map. Successful backedges can still
elide both tuples. An unsupported shape or a missing value goes back to
ordinary dispatch at the last checkpoint.

For a call reached with a recoverable pair, the compiler preserves
scratch values even when the next-use scan considers them dead. An
overwritten source, an ambiguous alias, an earlier lost temporary or
insufficient room prevents a partial commit. After checking for seven
free words and charging the prefix, the leaf writes the physical and
spilled registers to the current stack window. It restores the original
argument triple, the returned pair and the extracted tags. The helper's
private argument tuple never escapes the helper and is elided. There is
no safepoint between the charge and publication. The executor resumes
at the uncharged call with normal roots and still owns frame checks,
collection, stack growth, failure and dispatch. No window pointer
survives the native invocation.

The limb checks cover three arms with wide arguments, an unmatched
byte returned in its original pair, a truncated binary and a waiting
peer. An exact-grant test compares every register at a call, forces
collection, executes one reduction and collects both frames again.
The full differential sweep covers 223,164 boundaries. Heap consumption
can differ when helper tuples are elided. The heap cursor checks for
explicit constructor and ordinary register-call fixtures remain in place.

[Forest before and after, with separate lookup counters](../bench/runs/jit-match/README.md)

## Bulk grid input on limb

The [bulk cursor](../docs/collections.md#feeding-a-collection-from-input)
is a library change supported by both launchers. It leaves the checked
lookup and Forest source unchanged. The first row's width scan now uses
a binary offset. Because this scan can compile independently, the
`grid_rows` test builds its one-row map directly. Its zero-native-work
assertion now isolates the row-map fallback. With this fixture the JIT
oracle checked 221,648 boundaries. The puzzle tests still exercise
`add_row`, both cursor sizes and cancellation through a reader actor.

[Matched bulk input measurements](../bench/runs/grid-bulk/README.md)

## AMD64 verification on zombie

The full suite and JIT checks passed with 6c, including all 221,648
grant boundaries, moving GC across the match call and peer progress.
With the original reader, M36 reduced median Forest time from 6.365
to 4.015 ms for Part One and from 16.678 to 15.516 ms for Part Two.
Switching to bulk input brought those medians to 2.285 and 13.740 ms.
Both answers and the reduction counts for each image held in every run.

[AMD64 controls, trials and reproduction](../bench/runs/m36-amd64/README.md)
