# Experimental ARM64 and AMD64 JIT

On ARM64, enable the JIT or run `mk jit-check` only on a kernel containing the upstream segflush rounding fix (9front commit `4caf6c1b` or equivalent). An older kernel can panic during code publication. The opt-in assumes this prerequisite; rebuilding a fixed kernel needs no Nervous change.

On AMD64 the emitter reserves a 4 KiB page before the code. This keeps
the entire flush inside the segment even on the older kernel tested on
zombie. Both backends call segflush before the first invocation.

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
back to that header. The current limits are one recurrence site and one register-call
site per function, sixteen total loop sites per run and fewer than
1,024 internal operations per loop. Generated code fits in 4 KiB on ARM64
and under 16 KiB on AMD64. Oversized sites stay interpreted.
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
limits and multiple schedulers bypass this compiler.

[Implementation and measurements](../../milestones/35-arm64-loop-jit.md)

## AVL lookup eligibility

The regular build and install produce the standard interpreter. On ARM64 and AMD64 the separate `nervous-jit` executable requires all of the following before it publishes an AVL walk:

- The environment value `nervous_avljit=1`.
- One Nervous scheduler.
- A hot verified bytecode shape matching the two-child lookup recurrence. No function name selects it.

Other architectures build an interpreter-only `nervous-jit`. On either supported architecture, zero AVL sites and zero descents mean the AVL walk stayed interpreted. Tracing, forced GC and finite work limits bypass the native walk. Boxed keys, tuple mismatches, hits, misses and short remaining budgets return control to the interpreter. Ordinary GC and scheduler yields see the committed VM registers and the original reduction charge.

The JIT publishes executable segments through segflush. The code mapping remains writable and is treated as immutable once published. This experimental target neither builds nor installs a kernel. The optional prelinked build remains available separately via `mk native`.

## Verification

`mk jit-check` compares the stock interpreter and both settings of the optional executable using identical saved bytecode. It checks integer-key hits and misses, boxed keys, forced collections, reduction counts, single-scheduler peer progress during a deep traversal, and fallback with two schedulers. On both backends it requires positive native activity for eligible enabled runs and zero for the controls. The shared AVL leaf in `lib/avljit.c` specializes tuple field offsets after validating the instruction sequence. The original ARM64 sketch is in `walk.s`.

## Backend contract

`lib/loopjit.c` and `lib/avljit.c` lower verified bytecode into the private
leaf operations in `lib/jitcode.h`. The saved bytecode is unchanged.
The ARM64 encoder maps registers directly to X0 through X17. On AMD64,
6c passes the snapshot in BP and expects the result in AX. The emitter
keeps R1 through R9, the snapshot, fuel and scratch in registers. R10
through R15 use six private stack slots, separate from the compiler's
snapshot spills. The spill statistic counts only the latter. Neither
backend calls out or allocates while the leaf has live terms.
AMD64 branches use byte offsets resolved after emission. Literal loads
and moves must preserve comparison flags until a conditional branch.

[Matched ARM64 and AMD64 measurements](../../bench/runs/jit-backends/README.md)

The loop checks also compare full live frames and pending charges against
the interpreter at twelve grant sizes and all eight starting work remainders.
They exercise register swaps, multiplication, binary pattern failure, a
bounds fault, integer widening, and a competing actor. The tagged fixtures
also check mixed tuple arities, a nonnumeric field, a binary in register 2,
and moving GC at nested folds and before tuple construction. Try
`point_fair` in place of `scan` above. It folds 5000 pairs and requires
another actor to run before the result 25005000 can be returned.
