# Experimental ARM64 and AMD64 JIT

For Apple Silicon, see the [macOS launcher and JIT checks](../../platform/darwin/README.md#arm64-jit). It uses the same ARM64 emitter with a Darwin executable mapping.

On 9front ARM64, enable the JIT or run `mk jit-check` only on a kernel containing the upstream segflush rounding fix (9front commit `4caf6c1b` or equivalent). An older kernel can panic during code publication. The opt-in assumes this prerequisite; rebuilding a fixed kernel needs no Nervous change.

On AMD64 the emitter reserves a 4 KiB page before the code. This keeps
the entire flush inside the segment even on the older kernel tested on
zombie. Both 9front backends call segflush before the first invocation.
This synchronizes instruction visibility. It does not make the code
read-only. Use the interpreter or a prelinked build if the deployment
requires strict write/execute separation.

On AMD64, if the final segdetach fails, the backend reports the error
and disables further pins and code generation for the process lifetime.
It cannot safely assume the old address still belongs to the arena.
Execution falls back to the interpreter. At most one 388 KiB mapping
(including the leading page) can be retained until process exit.

From the project root on 9front:

```rc
mk jit
nervous_avljit=1 ./nervous-jit -s -p 1 -L lib -r tests/jit/boxed.nv main
mk jit-check
```

The example prints 1920 on stdout. On the supported configuration, stderr includes a line beginning with `stats: AVL JIT` and positive site and descent counts. A site is a verified lookup loop with published native code. A descent advances one tree edge in that code. The switch applies only to that rc command. Leave it unset or set it to 0 to interpret the same program. Source and saved bytecode use the same scheduled executor, for example:

```rc
./nervous -L lib -c tests/jit/boxed.nv >/tmp/boxed.nvb
nervous_avljit=1 ./nervous-jit -s -p 1 -X /tmp/boxed.nvb main
```

## Multicore on 9front

Run this on AMD64 or on ARM64 with the segflush fix described above.
After `mk jit`, the test should return 136. Check for positive loop
batches and AVL descents. An answer alone also passes on fallback.

```rc
nervous_gcstress=0 nervous_multijit=1 nervous_loopjit=1 nervous_avljit=1 ./nervous-jit -p 4 -s -L lib -r tests/jit/multicore.nv race
```

With two or more schedulers, `nervous_multijit=1` allows either compiler
to share code. Each still needs its own switch. Without this opt-in,
or on an unsupported backend, multicore execution stays interpreted.
One scheduler keeps its existing settings. Saved bytecode is unchanged.

The shared loop path starts at a verified recur backedge. It handles
guarded callbacks, including supported allocating hash map updates.
The AVL compiler can publish matching lookup templates at startup.
Adaptive calls, linked children, recursive returns, tuple helper
compilation, pair promotion and entry or return probes stay on the
single-scheduler path. Ordinary GC, including offloaded collection,
can run between native batches. Trace, GC stress and explicit heap or
work limits select the interpreter.

A shared loop that inlines a callback can publish a second guarded
block for a different hot function in the same retained register.
For example, concurrent callers of `lists.foldl` can use both an
arithmetic callback and a callback that updates a hash map. The
blocks share the existing code and compilation budgets. A third
callback uses the interpreter. A failed second compilation leaves
the first block intact and closes the second slot for this image.
This applies only to the shared loop JIT. Set `nervous_callbackvariants=0`
to keep one specialization or `nervous_callbackjit=0` to disable
callback inlining.

The compiling scheduler finishes the code and its metadata before
publishing the site state. On 9front it calls `coherence()` before the
atomic exchange, including when it releases the compiler lock. Readers
use `agetl` before following the second callback pointer. This orders
shared data. Instruction cache maintenance still uses `segflush`.

On ARM64, a scheduler also executes an instruction synchronization
barrier (ISB) after selecting a shared block and before first entering
it. [Arm explains why the executing core needs this step](https://developer.arm.com/community/arm-community-blogs/b/architectures-and-processors-blog/posts/caches-self-modifying-code-working-with-threads).
Each scheduler tracks the primary and second callback separately.
The scheduler that receives a migrating actor uses its own record.
All shared AVL templates are published before fork, so a single ISB
on that scheduler's first AVL entry covers the whole set. AMD64 uses
an empty hook. Single-scheduler entry skips these checks.

This relies on one execution thread per scheduler, normal context
synchronization when the OS moves a thread between CPUs, and immutable
blocks until join. Shutdown discards the records. Reusing or patching
a live block would require a new publication and synchronization scheme.
On 9front, custom ARM64 builds linking the JIT directly must assemble
`lib/jitsync.v8.s` with `7a` and link the resulting object. `mk jit`
does this automatically.

`mk jit-check` exercises both callbacks in opposite orders on two
scheduler processes, checks native updates on the reader, and counts
first-use hooks across repeated calls and AVL lookups.

Run the following command with `sum_first` and `map_first`. Each returns
`'ok`. Look for `JIT callbacks 2 sites` and committed `JIT updates`.
Both entries check that later calls read fresh captures and the original
map still holds its old values.

```rc
nervous_gcstress=0 nervous_multijit=1 nervous_loopjit=1 ./nervous-jit -p 4 -s -L lib -r tests/jit/multicore.nv sum_first
```

With `-s`, each `JIT worker` row attributes committed batches and reductions
to a scheduler. A migration means the actor last committed a batch on
another scheduler. A migrated resume also consumed a saved retry on this
batch. These are subsets of runtime activity. The AVL line reports
actual descents independently of its prepublished sites.

[Publication and lifetime](../../milestones/47-multicore-jit.md) |
[Scaling and Erlang comparison](../../bench/runs/m47-multicore/README.md) |
[Paired 9front results](../../bench/runs/m47-zombie/shared/README.md)

## Shared code arena

On 9front ARM64 and AMD64 the loop and AVL compilers share one
executable segment. Either switch works independently.
To exercise both, run Hill Climbing on a large grid.

```rc
mk jit
nervous_loopjit=1 nervous_avljit=1 ./nervous-jit -s -p 1 -L lib -I -r examples/hill_climbing.nv main <grid
```

Check the loop batches and AVL descents in the two statistics lines.
Small inputs may finish before a site becomes hot. There is no
additional arena switch.

One scheduler reserves the segment on first publication. In multicore
mode the compilers attach it before the scheduler processes fork with
`RFMEM`. Each participating compiler holds a reference until join, even
if the first flush fails. Failure to attach leaves that compiler off.
The loop compiler admits blocks by emitted size rounded up to 64 bytes.
Each of eight unpublished AVL lookups has 128 bytes held for it on ARM64
or 1 KiB on AMD64. This leaves 95 KiB and 376 KiB respectively available
to loops at startup. After a lookup publishes, any unused allowance
becomes available to loops. An oversized lookup falls back.

| Backend | Maximum per block | Leading page | Virtual reservation |
| --- | ---: | ---: | ---: |
| ARM64 | 4 KiB | none | 96 KiB |
| AMD64 | 16 KiB | 4 KiB | 388 KiB |

AMD64 retains a leading page for older kernels and starts each flush
at the page containing the new block. The flush includes the last byte
of the block, including when code crosses a page boundary. The
reservation is an address range. The [Forest measurements on zombie](../../bench/runs/m38-arena6/README.md)
used 7,488 bytes for eight blocks including alignment.

Each backend packs actual code at 64-byte boundaries. It advances
the offset and increments the live count only after segflush succeeds.
A failed request leaves earlier code callable and the new site uses
the existing fallback. The mapping stays writable, but published code
never moves or changes. Each published site releases one reference.
Individual releases leave the remaining addresses intact until the
last release detaches the whole segment.

This reduces the number of required process segment slots to one.
On limb the previous backend could attach only five blocks in
the [mixed workload study](../../bench/runs/m38-mixedjit/README.md).
Running both Forest solvers in one process showed how the first solver
could prevent the second from compiling. The [M39 arena runs](../../bench/runs/m39-admit/README.md)
exercise both byte pressure and the compilation budget.

## Hot loops

Set `nervous_loopjit=1` for the scheduled launcher with one scheduler on ARM64 or AMD64.
This switch works independently of `nervous_avljit`. Both use the separate
executable built by `mk jit`.

```rc
nervous_loopjit=1 ./nervous-jit -s -p 1 -L lib -r tests/jit/loops.nv arithmetic
./nervous -L lib -c tests/jit/loops.nv >/tmp/loops.nvb
nervous_loopjit=1 ./nervous-jit -s -p 1 -X /tmp/loops.nvb scan
```

Expect 200010000 and 15000. The `stats: loop JIT` line counts published sites,
batches that committed work, and reductions charged to
those batches. A published site can have zero batches when arguments fail
the entry guards. Both source and saved modules undergo ordinary verification.

After 64 eligible recurrences in a function, the compiler follows forward
branches from the observed header. It emits native code for supported paths
back to that header. The current limits are one recurrence, one inlined call chain and
one caller continuation per function and fewer than 1,024 internal operations
per loop. Generated code fits in 4 KiB on ARM64
and under 16 KiB on AMD64. Oversized sites stay interpreted.
All three kinds share 512 compilation attempts per run. A candidate
reaching the hot threshold gets one chance. Failed matches, oversized
blocks and failed publication all count. The limit bounds the number
of compilation attempts, with no charge against actor reductions.
Existing code keeps running. The independent AVL compiler can still
publish. The `stats: JIT admission` line reports attempts, candidates
skipped when the budget or loop space was exhausted, and bytes left
for loops. A block larger than the remaining space can fail while a
later, smaller one still fits.

Registers 1 through 15 can carry tagged values, including lists, tuples and
binaries. A list or tuple test checks the tag and exact header before any
field load. A field can hold any term. Arithmetic checks the small-integer
tag on the path that needs it. Indexed byte reads check the binary kind
and bounds.
Supported operations include integer constants, moves, addition, subtraction,
multiplication with signed 32-bit factors, comparisons and branches.

## Register allocation and grid reads

Standalone loops keep their recurrence arguments in fixed registers and
allocate temporary values separately on each branch. Up to 15 retained
arguments fit. A larger bytecode register number can use a free register,
reuse a dead value's register or spill a live value to a temporary slot.
The compiler counts emitted grid reads, spills and reloads in
`stats: JIT code`. These are static instruction counts. Refer to the
batches and reductions line for execution activity.

The JIT recognizes the verified flat-grid path of three-argument
`bytegrid.get` and its byte helper. It can compare the returned pair
with a literal or extract the byte without constructing temporary tuples.
It checks integer tags, coordinates, dimensions and binary bounds. Row
maps, unsupported helpers, insufficient frame space and guard failures
go through ordinary execution. Try both entries on a Forest input.

```rc
./nervous -L lib -c examples/foggy_forest.nv >/tmp/forest.nvb
for(entry in main part2)
    nervous_loopjit=1 ./nervous-jit -s -p 1 -I -X /tmp/forest.nvb $entry <input
```

For a checked flat read, successive matching arms that unpack the same
`${'ok, byte}` can reuse the byte. A supported arm can reach an ordinary
call without repeating the lookup. The JIT restores the complete caller
before the executor dispatches that call. `stats: JIT matches` counts
these exits and the subset that traversed more than one arm. A call
that still needs to grow the stack, collect or raise a fault follows
normal VM rules. See the [Forest comparison](../../bench/runs/jit-match/README.md).

## Resuming a scheduled loop

Once a standalone loop has completed work, the next iteration may need
more reductions than the scheduler has left to give. The actor can yield
at the last committed header and retry there on its next turn. It joins
the usual FIFO. No extra reductions are granted. Returning unused budget
can change dispatch boundaries and the interleaving of actors.

The `stats: JIT slices` line counts pauses and retries that commit native
work. A small grant, tracing, a resource limit or a failed guard can send
the retry through ordinary dispatch. The executor can make progress even
with a single reduction. The VM frame owns all live terms during the pause.
Inline call chains retain their separate frame checkpoints.

## Compiling through register calls

The same switch enables call compilation. A standalone loop can inline
a two-argument helper that compares small integers and returns either
argument or a small integer constant. The compiler follows both arms
of the verified bytecode, including moves and forward jumps, and charges
the instructions on the selected arm. Try the list scan and nested scanner:

```rc
nervous_loopjit=1 ./nervous-jit -s -p 1 -r bench/sonar-list.nv main
nervous_loopjit=1 ./nervous-jit -s -p 1 -L lib -r tests/jit/loops.nv calls
```

Expect `${262144, 264192}` and `321600`. The `stats: JIT calls` line counts batches that returned to the
outer caller and batches that left VM frames behind. The last number counts
suspensions inside an inlined child and is a subset of the second number.

After 64 eligible register calls the JIT considers a chain of up to three
distinct functions with one direct call site per caller and a recurrence at
each register entry. It can also compile a single binary scanner or list fold at call
entry. Each entry needs its loop header immediately after argument unpacking.
The generated code can return tagged values or known atoms. A compiled
call needs enough space for the entire chain in the existing stack and frame
limit. Other calls use the ordinary executor.

A bounds failure, arithmetic overflow or a short grant discards speculative
work. The VM restores live registers, destination registers and return PCs
from the last checkpoint. Normal dispatch can finish an interrupted
iteration and re-enter compiled code at the next backedge. A standalone
tagged loop can commit a prefix before a tuple or list allocation while
its register layout still matches the VM. This saves the resume PC and
live terms before the executor runs the instruction and handles any GC. No raw binary
pointer crosses a yield. Tracing, forced collection, explicit heap or work
limits bypass this compiler. See the [multicore subset](#multicore-on-9front).

[Implementation and measurements](../../milestones/35-arm64-loop-jit.md)

## Skipping exhausted probes

The single-scheduler loop JIT keeps one byte per function beside its
site table. A failed one-shot compilation retires further checks for
that path. A temporary guard, GC or budget failure keeps the site
eligible. A published call chain or paired return has its own bit.
All flags expire with the loaded module.

The JIT build can keep an ordinary register call in the fast interpreter
when the whole frame fits, no GC or limit check is pending and neither
native call nor entry can apply. A return to an ordinary caller stays
there too. The general executor handles stack growth, root completion
and possible native continuations. See the [Mac comparison](../../bench/runs/m42-probes/README.md)
and [grant test](../../tests/jit/grants.c).

## Direct calls on ARM64

On fixed ARM64, `nervous_loopjit=1` with one scheduler also enables
a direct call to a separately compiled loop and a return to the generated
caller. AMD64 supports [recursive calls within one block](recursive.md).
Calls between separate native blocks still require ARM64. Use the same
executable for comparisons.

```rc
mk jit
nervous_loopjit=1 ./nervous-jit -p 1 -s -L lib -r tests/jit/loops.nv through_fair
nervous_loopjit=1 ./nervous-jit -p 1 -s -L lib -I -r examples/foggy_forest.nv main <input
nervous_loopjit=1 nervous_nested=0 ./nervous-jit -p 1 -s -L lib -I -r examples/foggy_forest.nv main <input
```

- `nervous_nested=0` disables the checked-grid extension. Simple direct
  leaf calls stay eligible.
- `nervous_direct=0` disables both direct paths and single-block recursive
  calls. Ordinary compiled loops, VM frame transitions and inlined chains
  remain eligible.
- On ARM64, `nervous_rebuild=0` disables [recursive tuple construction](recursive.md#allocating-recursive-returns-on-arm64)
  while leaving compiled folds enabled. `nervous_direct=0` also disables
  this path.
- On ARM64, `nervous_termjit=0` disables [general comparisons during
  descent](recursive.md#structured-keys-on-arm64). Small integers stay
  native. This control requires recursive rebuild. The `JIT termcmp`
  line counts committed general comparisons, visits and limited attempts.
- On ARM64, `nervous_tuplejit=0` disables [small tuple helpers](recursive.md#small-tuple-helpers-on-arm64)
  independently of recursive returns. `nervous_direct=0` disables both.
  The `JIT tuples` line counts successful returns and reductions included
  in the loop totals.
- An unset or empty control uses its default. A value of 1 allows a
  path. These controls require the loop JIT.

With `-s`, `stats: JIT direct` gives the total completed direct calls,
the subset containing checked grid reads, and the number of discarded
grid attempts. An attempt becomes a completion only after the caller's
next recurrence commits. Retries can exceed the number of calls.
`through_fair` returns 64 and exercises the simple leaf case. Forest
Part One exercises the grid case on a sufficiently large input.

The compiler checks the register-call entry, arguments and a straight
path from the return to a constructing recurrence. One level of generated
calls is supported. The child can include inlined, bounds-checked grid
reads. It cannot allocate, expose a partial frame or link another child.
The grid target can become available after the caller compiles. Each
entry rechecks eligibility and space for the ordinary frames. An
unavailable target uses the existing pre-call checkpoint.

### Adaptive path selection

The ARM64 loop JIT selects a native path automatically when a direct
leaf loop and a compiled call chain share the same verified entry.
A direct loop can finish a caller's allocation with the child result.
A chain can avoid replaying a long helper. The first choice is made
during warmup. A direct loop with a child restart map and demonstrated
progress stays direct. Otherwise the JIT can publish a chain too,
subject to the usual arena and compilation budgets.

At the next eligible call each actor starts with the direct loop.
A committed iteration or a saved child counts as progress, even near
the end of a turn. A miss counts only with at least 250 reductions
left at entry and a return other than an immediate unchanged-fuel
fallback. This avoids penalizing a call that had too little time or
could not reserve heap space for its result. When at most half of the
counted attempts made progress, the next 64 calls use the chain
before another direct trial. No observations means no change.

The actor keeps up to five recently called functions in 40 bytes
allocated on first use. Entries hold indices and counters only.
A resume can consult history without allocating or evicting another
function. On allocation failure the chain still works. Retries are
spaced by 1, 2, 4, 8 and then 16 eligible calls. The executor frees
the cache at teardown and includes its payload in memory snapshots.

The selector has no separate switch. It requires direct calls,
one scheduler and the opt-in ARM64 loop JIT. AMD64 keeps compiled
frames. Child saving still requires `nervous_child=1`. Inspect
`stats: JIT direct`, `stats: JIT calls` and `stats: JIT child`
together. The totals include warmup.

```rc
nervous_loopjit=1 ./nervous-jit -p 1 -s -r tests/jit/selector.nv small
nervous_loopjit=1 ./nervous-jit -p 1 -s -r tests/jit/selector.nv large
```

Expect 489216 and 27482112. [M39 measurements on both hosts](../../bench/runs/m39-integrated/README.md)

### Paired register calls

On ARM64 the single-scheduler loop JIT can join a hot sequence starting
with an empty list and two register calls. It checks verified instructions,
with up to 15 moves before the first call and 15 moves or forward jumps
between calls. The first target must already have a linked, tagged loop
and an adaptive chain. The second needs a single-frame tagged chain.
Grid helpers, prefix exits and child restart maps on the first loop
are ineligible. The actor must prefer direct execution for the first call.

After checking room for the list and the VM frames, the executor
initializes the empty list. The generated block stages arguments in
bytecode order, calls existing native targets and writes results into
the real caller. It charges the original instructions against the same
turn. A partial call becomes an ordinary frame before control returns
to the scheduler or collector. If the first call finishes later, its
return PC can select just the second half. No actor stores a code
pointer across turns.

The module can allocate a table of 64 sites (3 KiB on ARM64). A busy
slot, missing target or failed allocation leaves ordinary execution
available. Published blocks share the loop arena and attempt budget.
The actor needs no additional history. Tracing, GC stress, explicit
heap limits and disabled direct calls bypass this path.

```rc
nervous_loopjit=1 ./nervous-jit -p 1 -s -r tests/jit/selector.nv pair_fair
nervous_loopjit=1 nervous_pairs=0 ./nervous-jit -p 1 -s -r tests/jit/selector.nv paired
```

Both print 35840. The first also requires a competing actor to reply.
In `stats: JIT pairs`, entered counts starts, returned counts both calls
finishing together, first and second count interrupted calls from those
starts, and resumed counts entries at a later first return. A stop between
calls needs no extra frame. The second command disables pairing alone.
The JIT executor can still handle small integer tests and re-enter fast
dispatch at a move. [M40 measurements](../../bench/runs/m40-calls/README.md)

### Native continuation

By default the caller saves its budget before staging the arguments. A return
only becomes visible when the caller also finishes the iteration.
For a direct leaf call, running out of reductions inside the child or
while constructing the caller's result cancels that iteration. The
caller restores its saved budget. If it has completed earlier iterations
on this turn, the actor can yield at the last committed loop header.
It rejoins the runnable queue at the usual 1,000-reduction quantum.

On the next turn the actor starts the unfinished iteration again.
The VM frame holds the roots across a moving collection. No native
stack or partially constructed result survives the yield. If the
first iteration cannot finish, ordinary dispatch makes progress.
Guard failures still take their existing fallback. Checked grid calls
retain their own match reconstruction and retry path.

Check `stats: JIT slices` for pauses and productive native resumes.
A retry that falls back immediately only contributes to the pause
count. This can happen often with children longer than one quantum.
The continuation itself uses no predictor. [Selection history](#adaptive-path-selection) applies to eligible calls into competing paths.
[Measured effects and controls](../../bench/runs/m38-continuation/README.md)

### Resumable child calls

On ARM64 with a fixed kernel and one scheduler, set `nervous_child=1`
alongside `nervous_loopjit=1`. Only the exact value `1` opts in.
For a side-by-side check, start with the variable unset.

```rc
mk jit
nervous_loopjit=1 ./nervous-jit -s -p 1 -r tests/jit/child.nv child_fair
nervous_loopjit=1 nervous_child=1 ./nervous-jit -s -p 1 -r tests/jit/child.nv child_fair
```

Both runs print 2885505024. Look for a positive saved count on the
second run. In `stats: JIT child`, `saved` counts incomplete children
saved at a charged loop header. `suffix` counts returned values saved
at the instruction after the call. The slice counters include both
types of pause and count a resume only when native execution advances.
The direct completion count can decrease as work spans more turns.

If no parent iteration has committed in this batch, a short direct
leaf can now yield with its arguments in a normal child frame and
its caller at the return PC. A short result construction instead
leaves the returned term in the caller's destination register.
The next turn can enter the compiled child or the compiled continuation.
All GC roots are ordinary VM registers. No generated stack or pointer
into a code block survives the yield. If eligibility changes, ordinary
dispatch continues from the saved PC with the same reduction balance.

This requires a verified register call, an unchanged caller header,
a recoverable mapping of scratch registers and space for the ordinary
child frame. A batch with prior commits keeps the parent-header retry.
Grid calls retain their own fallback. `nervous_direct=0`, multiple
schedulers, tracing, GC stress and explicit heap limits bypass child
saving. AMD64 retains its existing frame path even when requested.
Neither the 1,000-reduction quantum nor per-actor storage changes.

In M38, a hot chain could replace a useful resumable loop during warmup.
[M39](#adaptive-path-selection) retains that loop once it has made
progress. Measure the workload before enabling child saving for a service.
[Fixed-length results](../../bench/runs/m38-child/README.md)

`mk jit-check` compares leaf and grid calls with the interpreter across
grant boundaries and moving GC. It also checks frame limits, faults,
long helpers, peer progress and opt-outs. [M37 measurements and rerun
instructions](../../bench/runs/m37-integrated/README.md)

## Register calls with ordinary VM frames

The one-scheduler `nervous_loopjit=1` setting also covers hot calls that
cannot be fully inlined. Try the following from the project root.

```rc
nervous_loopjit=1 ./nervous-jit -p 1 -s -L lib -r tests/jit/loops.nv through_fair
```

The answer is 64. To force the frame path on ARM64, add
`nervous_direct=0` before the command. The three `stats: JIT frames` counts measure different
events. **Entered** counts register-call entries that immediately commit
native work. **Returned** counts actual return instructions executed by
a compiled loop, including after a yield. **Continued** counts compiled
caller continuations that reach their own recur after a return. An
interpreted child can also feed a compiled continuation. These counts
can differ. The older JIT calls line measures the separate inlining path.

A tail call can also enter an already compiled loop when the bytecode
unpacks precisely its argument tuple and the loop has no partial-prefix
checkpoint. The executor charges the unpack instructions and preserves
the tuple until the first completed recurrence. The separate
`stats: JIT tail` counter counts productive tail entries. To exercise
this route run the Sonar command above.

When a direct link is unavailable, the executor pushes and pops ordinary VM frames. The callee can
start directly in generated code only when its loop header is exactly
the verified register-call entry. The compiler considers one return PC
per caller, looking ahead at most 64 instructions for a recurrence.
It can use the retained registers and the real returned term. A use of
any unavailable temporary rejects that path. Unsupported continuations
and short grants leave control at the return PC. Root results still use
the normal copy and limit checks. See the [measurements](../../bench/runs/jit-frames/README.md).

## Guarded callbacks

See [recursive folds](recursive.md) for register preservation on ARM64
and AMD64, runtime atom tests, inlined callbacks on return and map fold
timings.

The single-scheduler ARM64 and AMD64 loop JITs can inline a small function
passed as a value. The interpreter also supports [indirect register
entry](../../docs/bytecode.md#indirect-register-entry) with JIT disabled.
The following runs return 25,171,968 and check that a peer made progress.

```rc
mk jit
nervous_loopjit=1 ./nervous-jit -p 1 -s -L lib -r tests/jit/callbacks.nv fair
nervous_loopjit=1 nervous_callbackjit=0 ./nervous-jit -p 1 -s -L lib -r tests/jit/callbacks.nv fair
```

At the last two warmup visits the compiler samples the first retained
function register. A match gives it one speculative target within the
ordinary site and compilation limits. It emits a check of the function
header, capture count and tagged code identity at each inlined `apply`.
Every invocation loads its own captures. Neither the code nor the
site retains a pointer into an actor heap. A changed callback or an
arithmetic guard failure returns to the last committed checkpoint.
No failed iteration consumes reductions or repeats an effect.

The target needs a verified argument entry and a straight-line return
using small integer literals, moves, checked addition, subtraction
or multiplication, or simply returning an input. Registers must fit the
bounded allocator. The caller must have room for the ordinary frame.
A supported final `hashmap.put` or `hashmap.remove` can also use a guarded
update loop. A failed preparation returns to the interpreter at a committed
header. Other allocating, branching or effectful helpers use dispatch.
For `apply` the loop charges the call, full unpack sequence, body and
return within the existing quantum. A tagged loop calling an eligible
leaf directly through `callregs` uses the same compiler. The verifier
already resolved the target and the call skips the unpack sequence,
so that path has no closure check or unpack charge. Setting
`nervous_callbackjit=0` turns off both kinds of leaf inlining. The normal
JIT exclusions for tracing, stress and explicit limits apply.

On AMD64 the compiler emits the callback body inside the caller's
loop using the existing operations, including the private slots for
expression registers 10 through 15. Linking separate native blocks still
requires `nvjitcanlink()`. This remains disabled on AMD64. A run can
therefore report an inlined callback with zero `JIT direct` completions.

`stats: JIT callbacks` counts published sites containing an inlined
indirect callback. A fixed `callregs` alone does not increment it.
The loop reduction statistic includes all native loops in
the run. [ARM64 timings](../../bench/runs/m43-calls/README.md) ·
[AMD64 timings](../../bench/runs/m43-calls/amd64-inline/README.md) ·
[Regression](../../tests/jit/callbacks.rc)

## Tuple and list allocation

The same `nervous_loopjit=1` switch enables native constructors. Run this
on a supported kernel after `mk jit`:

```rc
nervous_loopjit=1 ./nervous-jit -p 1 -s -L lib -r tests/jit/loops.nv heap_fair
```

The result is 5000. Look for a positive count on the `stats: JIT heap`
line. This counts committed words, including headers, across all actors.
It excludes speculative writes, interpreted allocation and collections.
A nonzero loop count with zero heap words can be normal for a scan.

A standalone loop can construct tuples of up to 15 fields, empty lists
and cons cells on a straight path to its own recur. The path must fit
the register and code limits. Generated code cannot grow the heap.
A room check includes the pressure from adopted messages. The executor
publishes the new heap position only for completed iterations and reloads
it after any yield or GC. A short grant, invalid tail or insufficient
room leaves the last complete checkpoint intact. Forced GC and explicit
heap limits still select ordinary dispatch. See [M36](../../milestones/36-native-allocation.md).

## AVL lookup eligibility

The regular build and install produce the standard interpreter. On ARM64 and AMD64 the separate `nervous-jit` executable requires all of the following before it publishes an AVL walk:

- The environment value `nervous_avljit=1`.
- One scheduler, or the [multicore opt-in](#multicore-on-9front) on 9front ARM64 or AMD64.
- A verified bytecode shape matching the two-child lookup recurrence. On one scheduler the site must also get hot. No function name selects it.

Other architectures build an interpreter-only `nervous-jit`. On either supported architecture, zero descents mean no tree edge was traversed natively. Tracing, forced GC and finite work limits bypass the native walk. Boxed keys, tuple mismatches, hits, misses and short remaining budgets return control to the interpreter. Ordinary GC and scheduler yields see the committed VM registers and the original reduction charge.

This experimental target neither builds nor installs a kernel. The optional prelinked build remains available separately via `mk native`.

## Verification

`mk jit-check` compares the stock interpreter and both settings of the optional executable using identical saved bytecode. It checks integer-key hits and misses, boxed keys, forced collections, reduction counts, single-scheduler peer progress during a deep traversal, and fallback with two schedulers. The [multicore checks](../../tests/jit/multicore.rc) exercise two and four schedulers plus forced migration between slices. On both backends it requires positive native activity for eligible enabled runs and zero for the controls. The shared AVL leaf in `lib/avljit.c` specializes tuple field offsets after validating the instruction sequence. The original ARM64 sketch is in `walk.s`.

On both architectures the [arena test](../../tests/jit/arena.c) redirects the
segment calls in its own backend object. It checks failed attachment,
first and later flush failures, a cross-page retry, capacity, partial
release and repeated teardown. On AMD64 it also injects a failed final
detach and checks both code producers and the shared pin path. The
[mixed fixture](../../tests/jit/arena.inc)
runs both publication orders. Each must publish more than five
loop sites and report both native loop batches and AVL descents.
The driver checks answers and reduction totals against the interpreter.

## Backend contract

`lib/loopjit.c` and `lib/avljit.c` lower verified bytecode into the private
leaf operations in `lib/jitcode.h`. The saved bytecode is unchanged.
The ARM64 encoder maps expression registers to X0 through X17.
On a direct call the caller saves X19 and LR in its snapshot, keeps
the parent base in X19 across BLR and restores both before any exit.
The child only touches X0 through X17. On AMD64,
6c passes the snapshot in BP and expects the result in AX. The emitter
keeps R1 through R9, the snapshot, fuel and scratch in registers. R10
through R15 use six private stack slots, separate from the compiler's
snapshot spills. The spill statistic counts only the latter. Neither
backend calls out or runs a collector while the leaf has live terms.
AMD64 branches use byte offsets resolved after emission. Literal loads
and moves must preserve comparison flags until a conditional branch.

[Matched ARM64 and AMD64 measurements](../../bench/runs/jit-backends/README.md) · [M36 checks and Forest on AMD64](../../bench/runs/m36-amd64/README.md)

The loop checks also compare full live frames and pending charges against
the interpreter at twelve grant sizes and all eight starting work remainders.
They exercise register swaps, multiplication, binary pattern failure, a
bounds fault, integer widening, and a competing actor. The tagged fixtures
also check mixed tuple arities, a nonnumeric field, a binary in register 2,
and moving GC at nested folds and before tuple construction. Try
`point_fair` in place of `scan` above. It folds 5000 pairs and requires
another actor to run before the result 25005000 can be returned.
