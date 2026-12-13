# M35 Experimental ARM64 and AMD64 loop JIT

The shared compiler lowers verified recurrence paths in the running VM.
It shares executable segment publication with the AVL JIT. Both switches
default to off. See the [build, kernel prerequisite and examples](../tools/jit/README.md).

## Execution

A completed recur establishes the register window and clears scratch
registers. The compiler follows paths through the bytecode, tracking known
integer registers, atom constants, writes and charges. Each native
backedge checks the remaining grant before committing any live registers.
The charge includes both instructions and fractional term visits. A failed
guard discards speculative register changes and leaves the last committed
iteration available to the interpreter. No allocation or VM call occurs in
the generated leaf. The scheduler owns the code until execution stops.

## Checks on limb

Run `mk jit-check` from the project root. The ARM64 differential tests
matched 123013 grant boundaries. They compare PCs, frame contents, reductions,
deferred work and final outcomes. The scan fairness fixture returned 15000
with 346042 reductions and 668 dispatches in both modes. The full regression
suite passed in an isolated ARM64 build with the JIT launcher as the CLI
and nervous_loopjit=1. Standalone C test executables use their usual objects.

## Initial loop-only timings

Medians in milliseconds on limb. Each mode used the same nervous-jit binary
and saved bytecode. Two launches per mode in off/on/on/off order, discarding
the first of eleven timed passes per launch. Input loading precedes timing.

| Work | Off | On | Speedup |
|---|---:|---:|---:|
| rotate(2000000, 0, 0) | 25.21 | 2.78 | 9.08x |
| Adjacent byte changes | 31.84 | 3.05 | 10.44x |
| Perilous Pier Part One | 693.42 | 514.29 | 1.35x |

The arithmetic probe uses rotate from tests/jit/loops.nv and checks
2000001000000. The two searches use 3999 mixed 128-byte rows from the
Perilous Pier length experiments and check 272903 and 415297. Both modes
used 72474608 and 1370484144 reductions per eleven-pass launch respectively.
The JIT covered 374942749 reductions in the Pier launch. In that build, short scans
enter through ordinary calls and return through the interpreter.
The earlier prelinked C experiment also compiled the calling loop and
measured 81.09 ms in a separate run.

## Compiled register calls on limb

The JIT now follows a short chain of direct register calls. In Perilous Pier
it can enter shortest, execute fits and stripe, and return the result in one
generated region. Inlining uses the verified operands and resolved function
indices. Each call boundary records the caller's live registers, resume PC
and result destination. A child return remains speculative until the next
checkpoint. A short grant can restore all three ordinary frames. A caller
that reaches its next recurrence can enter generated code again.

In addition to the original grant tests, the nested scanner matched 5776
boundaries on success, 1568 on a bounds fault and 600 with a frame limit.
The first two runs forced 48 and 8 moving collections with all three loop
frames live. The frame-limit control required system_limit and zero native
call batches. A separate Pier probe matched 70732 grant boundaries.

| Preloaded search | Loop JIT | With calls |
|---|---:|---:|
| Perilous Pier | 527.53 ms | 54.36 ms |
| Adjacent byte changes | 3.09 ms | 3.11 ms |

Four launches per build in ABBA BAAB order on limb with one scheduler and
the same saved bytecode. Discard the first pass of each eleven-pass launch
and take the median of the remaining forty. Every Pier launch used
1370484144 reductions and 1371520 dispatches. The new build charged
1324058045 reductions in generated code. The scanner control used 72474608
reductions and 73531 dispatches in both builds.

The Mac ran the matching pier.erl with `erl +S 1:1 -noshell -s pier main -s init stop`
four times. Its median was 69.87 ms, using the same warmup rule. Both programs
checked 415297 on the same 3999 mixed rows. This measures the search after
preloading, including the effect of running Nervous under virtualization.

[Raw limb ticks and frequencies](../bench/runs/arm64-jit-calls/call.samples)
use suffix 0 for the previous JIT and 1 for compiled calls.
[Mac samples](../bench/runs/arm64-jit-calls/erlang.ns) are nanoseconds.

## Tagged loops

The compiler can keep arbitrary VM terms in registers. It tracks the exact
header on the matching arm of a list or tuple test. A field load needs
that proof and a valid index. A move transfers the proof. A new iteration
checks the header again. Small-integer arithmetic and indexed binary reads
guard their operands at use. Wrong tags, overflows and out-of-range reads
leave the ordinary executor responsible for the result or fault.

At a standalone loop the compiler can hand off before allocation. It first charges only the completed prefix, saves the
resume PC and restores the live register map. The interpreter allocates
with all roots visible. Compiler-only constants and remapped temporaries disable
this exit. Inlined calls still use frame checkpoints. No heap pointer is
embedded in generated code.

On limb the five new probes matched the interpreter at 11872 grant
boundaries. They forced 336 collections across a tagged fold, a nested
call and the handoff to tuple construction. The 5000-pair fairness check
required a second actor to reply before a zero-timeout receive. It
returned 25005000 under the stock launcher and both JIT settings.

On the normal Forest bytecode, Part Two fell from 126.512 to 104.709 ms
against 7.581 ms on native Mac Erlang. The tagged JIT closed 18.3% of the
elapsed-time gap. Part One was flat. Its scan reaches tuple construction
after two guards and three moves. Compiling that short prefix slowed the
scan, so standalone handoffs require at least eight instructions' worth
of work. Full backedges still compile independently of this threshold.

[Forest trials and method](../bench/runs/arm64-jit-calls/transfer/README.md#tagged-loops)

## Register allocation and checked reads

The standalone loop compiler pins the recurrence arguments. It assigns
temporary VM registers to the remaining machine registers separately
along each forward path. On pressure, the allocator looks ahead up to
64 instructions and spills the value with the most distant next use
when all remaining values may be live. Spills are private to this leaf
invocation. Only a charged backedge can commit a remapped iteration.
A failed guard or short grant restores the previous header. Inlined
call chains still use their fixed register maps.

The loop compiler and native pack share the grid bytecode matcher.
After verifying the get and byte helper bodies, the JIT can inline the
checked flat read and consume the result with a literal pair comparison
or a checked byte projection. Each dimension must be below 2^30, which
bounds the computed offset. The binary length is checked independently.
The code also recognizes a checked triple-field projection at a register
call. The compiler charges the skipped VM instructions, order branches
and equality visits. It omits only temporary objects with no observable
use on a committed path.

On limb the wide fold emitted four spills and four reloads. The five
new differential probes compared 34351 grant boundaries and forced 136
collections. They exercise register pressure, bounds, a short binary,
a projected byte and the row-map fallback. Other checks change the byte
helper and require a peer to run during a warmed grid scan. The full
suite, JIT checks and native pack checks passed.

[Forest comparison and raw trials](../bench/runs/arm64-jit-calls/transfer/registers/README.md)

## Scheduled resumption and comparison helpers

The standalone loop emitter distinguishes a failed charge from
a guard exit. A scheduled actor that committed work before the failed
charge yields with its PC at the last completed header. The only extra
state is a one-based index of the verified recur instruction in NvExec.
The scheduler uses its normal FIFO. It can dispatch a peer sooner, with
the same upper bound on charged work. Standalone stepping retains the
original grant boundaries.

On redispatch the executor checks the header, reloads the VM registers
after any GC and offers the new grant without charging recur again. The
marker is consumed once. A zero grant leaves it alone. A positive grant
too small to commit work goes through the interpreter. Failed guards,
limits and disabled compilation still use ordinary dispatch. Inlined
call chains keep their existing checkpoint and return protocol.

A two-argument register call can select between small literals and its
arguments using a comparison. The compiler checks the resolved entry
and follows up to eight instructions on each arm. It accepts small
integer constants, moves, forward jumps and return. The comparison uses
two guarded small integers. The two branches preserve their separate
costs, including the equality visit or the second ordering charge.
Stack capacity and frame limits still apply. No function name selects
this optimization.

The full regression suite ran on limb with the JIT launcher and one
scheduler for eligible runs. The differential tests interleaved two
executors with different live roots, recorded 114 overlapping pauses,
forced 376 collections and exercised 116 single-reduction retries. They
also checked zero grants and switching to tracing, forced collection or
ordinary dispatch during a pause. Both CLI fairness checks required a
peer reply and native resumption. Comparison tests covered boxed values,
an invalid operand and a helper with an unsupported arm.

[Four-build timings and raw data](../bench/runs/arm64-jit-calls/resumption/README.md)
show Forest Part Two at 6.81 ms and Sonar at 2.72 ms. Both timings use
the general compiler on ordinary saved bytecode. The JIT remains opt-in.

## Shared lowering and AMD64

The compiler now emits private leaf operations. The build selects
`lib/jitarm64.c` or `lib/jitamd64.c` for both the AVL walk and hot loops.
The bytecode verifier, path selection, scheduler grants, root snapshots
and interpreter exits are shared. AMD64 patches relative branches after
layout and materializes multiword constants with MOV to preserve flags
between comparison and branch. The negative literal in `choice_probe`
caught an earlier encoding that incorrectly changed those flags.

Both backends passed `mk jit-check` with 186,599 differential boundaries,
114 overlapping pauses, 376 interleaved collections and 116 tiny retries.
Both full suites ran with the JIT launcher and both switches enabled.

The first run on zombie exposed an independent issue in the interpreter.
The old float test accepted a hardware trap because the diagnostic
contained the word overflow. The same input left a Broken process in the
stock build. Float arithmetic now masks an enabled overflow trap just for
the operation and restores the saved status and control before returning.
The regression compares exact diagnostics for all four operations and
checks guard failure and monitored child isolation from source and saved
bytecode at one and four schedulers.

[Matched trials](../bench/runs/jit-backends/README.md) measured Forest Part
Two at 6.55 ms on limb and 16.59 ms on zombie, respectively 18.92x and
17.41x faster than the same launcher with both switches off.
