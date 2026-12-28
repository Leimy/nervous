# Recursive folds in the ARM64 and AMD64 loop JITs

Run these commands in the project root on 9front/amd64 or 9front/arm64.
On ARM64, first check the [kernel prerequisite](README.md).

```rc
mk jit-check
mkdir -p /tmp/nervous
bc=/tmp/nervous/fold-$pid.nvb
./nervous -L lib -c bench/library.nv >$bc
nervous_gcstress=0 nervous_loopjit=1 ./nervous-jit -s -p 1 -X $bc folded 4096 256
rm $bc
```

Look for positive `JIT recursion` reductions and one `JIT callbacks`
site. Recursive reductions are **included** in `loop JIT`. A site
counts published code. Many invocations can reuse a site. This path uses
the existing opt-in single-scheduler loop JIT. Disable it with
`nervous_direct=0`. For the dynamic fold, `nervous_callbackjit=0`
also prevents compiling the return path.

## Nonallocating recursive folds

The recursive call and return stay inside a single compiled block.
The compiler branches back to the loop header with a new actor stack
window on descent and restores the parent on return. Both backends
support these operations. AMD64 keeps `nvjitcanlink()` false because
it cannot call a separately generated block. Expect positive
`JIT recursion` work and zero `JIT direct` completions there.

The compiler recognizes verified bytecode for an atom base case,
a tuple split, one recursive register call and a nonallocating return
path ending in tail recursion. It has no dependency on function names,
a specific key type or AVL layout. The independent three-field tree in
[recursive.nv](../../tests/jit/recursive.nv) exercises the same pattern.
A runtime atom test compares the term with the interned atom. The
specialized integer lookup emitter still gets priority when enabled.

Before descent, generated code checks for stack and reduction space
and saves the initialized caller registers in the actor's existing
stack. After the child returns, the key, value, other subtree and
function are available again. An inlined callback checks function
identity and reads captures from this invocation. The return, leaf
and tail step commit together. On a failed guard, insufficient budget
or a frame limit, the VM resumes from a complete checkpoint with
ordinary frame headers, PCs, destinations and GC roots. The outermost
return remains in the executor. The native machine stack does not grow
with the tree. No actor heap pointer is stored in the compiled site.

An allocating or effectful callback, changed function, unsupported
shape or numeric overflow can return to ordinary execution. Forced GC,
heap limits and multiple schedulers bypass this optimization. There
is no change to the bytecode, map API or 1,000-reduction default quantum.

## Checks

[Regression driver](../../tests/jit/recursive.rc) and
[grant oracle](../../tests/jit/grants.c). The recursive reference
disables compiled loops while retaining the register-call ABI. Tracing
would construct a different argument tuple. The oracle compares the
live frame stack and registers, PCs, partial work, reductions, results
and faults between execution modes. On limb at `4a58e9c2`, the six
probes covered 528,004 boundaries with 5,856 paired collections.
They include a malformed branch, overflow, a frame limit and a runtime
atom loop. The CLI tests also check changed captures, boxed integers,
floats and a sending callback. A warmed fold must let a signalled peer
run before its zero-timeout mailbox check. This checks progress without
bounding latency.

The same target runs the [four-argument tail-call checks](../../tests/jit/tail4.rc)
and [accessor checks](../../tests/jit/accessor.rc). Both compare reductions
across executors with normal heaps, forced collection and a heap limit.
The grant oracle also moves live roots and checks fallback at small budgets.

## Allocating recursive returns on ARM64

A different path handles non-tail recursion that builds a tuple as the
child returns. Run `mk jit-check` and try the command above with zero
folds. Look for `stats: JIT rebuild`. Compare with `nervous_rebuild=0`
to disable just this path. The counters count completed descents and
tuple returns, including terminal cases. Their charges are already in
the loop JIT totals. The earlier `JIT recursion` counters describe the
nonallocating fold.

The compiler looks for verified register calls to the same function,
with no existing loop entry. It examines at most two return paths in
functions of at most 128 instructions. The return PC selects the
continuation, so the two branches of a tree can rebuild differently.
Simple moves, projections, small-integer arithmetic, atom and tuple
guards, a verified accessor and a four-argument tail helper can precede
the final tuple. A guard may also transfer to an ordinary tail helper
such as the tree balancer. The compiler uses no map names or field
offsets specific to a library.

Every descent preserves initialized parent registers and creates a
normal child frame. Every allocation checks the space left in the
current chunk and the pressure from adopted fragments. The last guard
precedes all heap writes. Only a complete path commits its charge,
including comparison visits and ordering branches. Short grants, a
full stack, collection or a failed check leave a normal interpreter
checkpoint. There is no extra native call stack per recursive level.
Tracing, forced GC, explicit heap or work limits, multiple schedulers
and `nervous_direct=0` bypass this optimization. AMD64 retains its
existing paths.

The [constructor probes](../../tests/jit/rebuild.nv) include a tuple
copy, an integer countdown, persistent map updates and arithmetic
fallback. The [driver](../../tests/jit/rebuild.rc) checks peer progress
on one scheduler. See [construction and fold measurements](../../bench/map-build/rebuild/README.md).

## Structured keys on ARM64

Recursive rebuild can keep a descent native when its first `termcmp`
sees a structured value. Two small integers still compare directly in
generated code. Otherwise the block writes both terms to a temporary
buffer and returns to the executor before changing any actor register.
The executor uses `nvtermcomparew`, the same comparator as the
interpreter. It reenters the block with the tagged result. The sibling
arm at the same depth can reuse that result only after checking both
operands. Later comparisons in one descent still require small integers.

No actor can yield or collect while those terms are borrowed. The buffer
expires at the next depth or on fallback. The runtime counts visits in a
private work counter, checks the remaining grant again and commits the
charge with the frame. Eight visits consume one reduction. Fractional
work carries over just as in the interpreter. A comparison exceeding 64
visits returns to ordinary execution at the original checkpoint. This
bounds speculative traversal without changing the language limit.
Explicit heap or work limits, forced GC and multiple schedulers bypass
this path.

With the single-scheduler loop JIT on, set `nervous_termjit=0` to
disable general comparisons independently. The path also needs direct
calls and recursive rebuild. In `stats: JIT termcmp`, descents count
successful uses of the general comparator, visits count their traversal
work and limited counts speculative attempts that hit a limit. These
charges already appear in the loop totals.

The [tree probes](../../tests/jit/termcmp.nv) and
[driver](../../tests/jit/termcmp.rc) cover mixed numeric and structured
keys, both descent directions, replacements, 64 and 65 visits, budget
boundaries, moving collections and peer progress. See the
[matched measurements](../../bench/map-build/rebuild/README.md#structured-keys-on-limb).

## Small tuple helpers on ARM64

Inside the single-scheduler loop JIT, a hot register-entry function
such as `maps.node` can build its result tuple in native code. The
compiler considers functions of up to 64 instructions, including
ordinary register calls and four-argument tail entries. It recognizes
verified bytecode without consulting function names. Compilation starts
at 64 eligible entries and uses the shared arena and attempt limit.

The compiler follows at most one forward ordering branch, retaining the
bindings from before the test for the second arm. Both paths must prove
the same tuple size. An inlined accessor can return a small literal for
an atom or read a field after checking the tuple's shape. Other inputs,
arithmetic overflow and unsupported code go back to the interpreter.

Before entry the runtime checks the largest possible charge, the space
for the accessor frame, the frame limit, the current heap chunk and
adopted words. No heap writes occur before the last possible guard
failure. Generated code reports the executed path's charge, including
the cheaper atom arms. The executor pops the original frame, roots the
result in the caller and can resume a compiled recursive return. No
native pointer survives a scheduler turn. The 1,000-reduction quantum
and bytecode format are unchanged.

Use `nervous_tuplejit=0` to turn off just this path. It also requires
direct calls. Tracing, forced GC, explicit heap or work limits, multiple
schedulers and AMD64 use existing paths. The `JIT tuples` counters
report returns and reductions included in the loop JIT totals.

Run `mk jit-check` for the [helper probes](../../tests/jit/tuple.nv)
and [test driver](../../tests/jit/tuple.rc). They cover both entries,
unequal branch charges, moving GC, a third accessor clause, boxed
numbers, overflow, limits and peer progress. The four grant sweeps
on limb matched 26,440 interpreter boundaries with 72 paired collections.
See [map benchmarks](../../bench/map-build/rebuild/README.md#small-tuple-helpers-on-limb).

## Reading the measurements

Both timing studies below predate the change to `maps.put` in `4a58e9c2`.
They used the map library from `1e8a8ce6`. The command above uses the
current library. On limb at `4a58e9c2` it still returned 6,444,023,808,
with 32,196,238 reductions including 26,475,827 in recursive code.
For a separate comparison of the map library versions, see the
[height shortcut measurements](../../bench/map-build/height/README.md).

## Earlier ARM64 measurements

These runs preceded four-argument tail register entry. The AMD64
measurements below keep that optimization enabled in both builds.

The same verified `library.nvb` from revision `1e8a8ce6` built 4,096
entries, then ran 256 ordered passes with 1,048,576 callback visits.
All full Nervous tasks returned 6,444,023,808 with 33,590,818 reductions,
33,607 dispatches, no sends and 31 collections. Machine and bytecode
loading were outside the measured interval. Each task got a fresh
actor and heap. The first task includes JIT warmup. Eight blocks
rotated the platform and mode order on one Mac with one scheduler.
Linux used an ARM64 Alpine VM with HVF, macOS ran natively and limb
used 9front ARM64 under 9vz.

| Warm median, ms | Previous JIT | New JIT | Speedup | New build alone | New first task |
|---|---:|---:|---:|---:|---:|
| Linux HVF | 84.38 | 24.50 | 3.44x | 15.37 | 24.82 |
| Native macOS | 85.35 | 22.87 | 3.73x | 13.45 | 23.09 |
| 9front limb | 169.28 | 39.65 | 4.27x | 25.13 | 40.49 |

All eight blocks improved on each platform. The old Linux JIT had
one unusually slow block near 146 ms. The table retains it and
reports medians over all 32 warm tasks per case. Native Erlang on
the Mac with one scheduler and a reused ordered iterator took 71.04 ms
(previously 71.71). With no ordering requirement it took 21.11 ms.
These results apply to repeated ordered traversal of the same map.

Loop JIT coverage rose from 0.099% to 78.974% of all reductions.
Recursive code covered 93.56% of the work beyond the zero-pass build,
computed by dividing recursive reductions by full minus build reductions.
The build now accounts for roughly 59-63% of the median total.

## AMD64 on zombie

The [360 trials](../../bench/runs/amd64-recursive/trials.tsv) use the
same saved bytecode, with four-argument tail register entry enabled
in both builds. The 6c drivers differ only in the loop compiler.
Each of 12 blocks rotates the six cases below. Each case runs five
fresh tasks, with the first reported separately. Warm times are
medians of the remaining 48 tasks. Each full task builds 4,096 entries
with incremental puts and folds the map 256 times on one scheduler.

| Case in the data | First ms | Warm ms | Loop JIT reductions |
|---|---:|---:|---:|
| old-full, previous JIT | 379.08 | 372.49 | 0.099% |
| new-full, recursive JIT | 84.34 | 83.61 | 78.921% |
| new-disabled, `nervous_direct=0` | 373.06 | 373.61 | 0.099% |
| new-off, both JIT switches off | 372.12 | 369.58 | 0% |
| old-build, zero passes | 47.68 | 45.02 | 0.628% |
| new-build, zero passes | 46.26 | 44.88 | 0.628% |

The new path saved 288.89 ms (4.46x) and beat the old JIT in all 12
blocks. The same executable saved 290.00 ms against disabled recursion.
Construction was flat, with six wins each. The recursive batches
accounted for 93.50% of the reductions beyond the zero-pass control.
The final two columns of the data are process totals repeated for the
five tasks. Recursive work is included in native work.

All full tasks returned 6,444,023,808 with 33,590,818 reductions,
33,600 dispatches, no sends and 17 collections. The standard launcher
also reported 92,268 native recursive batches on a fresh run and zero
with `nervous_direct=0`. Zombie passed 592 general and 154 JIT checks.
The shared compiler also passed 170 JIT checks on limb.
