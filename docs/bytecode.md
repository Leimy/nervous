# Symbolic Bytecode v0

This is a canonical fixture and diagnostic format, not the final portable encoding.

## Module form

```text
module
const int 42
const atom ok
const func add
func add 4
0: loadk 1 0
1: return 1
end
```

Constants and functions are numbered in declaration order. Instruction labels are canonical decimal indices and must be contiguous from zero.

`const float 3ff8000000000000` declares 1.5 using sixteen lowercase hexadecimal digits in binary64 bit order. The reader rejects nonfinite constants. The appended term kind 6 identifies floats for `istype`.

## Instructions

```text
loadk dst const
move dst src
tuple dst first count
jump target
call dst function-const args
callregs dst function-const first count
tailcall function-const args
closure dst function-const first count
apply dst function-reg first count
tailapply function-reg first count
recur target count
return src
testatom src atom-const fail-target
testint src int-const fail-target
testfloat src float-const fail-target
floatbits dst src
bitsfloat dst src
termcmp dst left right
hput dst first 3
hget dst first 2
hremove dst first 2
hslot dst first 2
testeq left right fail-target
eqpair result-reg atom-const small-int-const
testlt left right fail-target
testle left right fail-target
testgt left right fail-target
testge left right fail-target
guardlt left right fail-target
guardle left right fail-target
guardgt left right fail-target
guardge left right fail-target
guardeq left right fail-target
guardne left right fail-target
testarity src arity fail-target
getelem dst tuple index
add dst left right
sub dst left right
mul dst left right
div dst left right
rem dst left right
lt dst left right
le dst left right
gt dst left right
ge dst left right
self dst
makeref dst
send dst pid message
spawn dst function-const args
spawn_monitor dst function-const args
monitor dst pid
demonitor dst ref
recvbegin value-dst found-dst
recvnext value-dst found-dst
recvtake
recvwait retry-target
exit reason
recvdeadline duration
recvwaitdeadline retry-target
print dst value
eprint dst value
guard fail-target
guardend
istype dst src kind
binalloc dst
binappint dst src value width-flags
binappbin dst src bin size
binappend dst src bin
bintestbinary src fail-target
binintget dst fail-target width-flags
binbinget dst size fail-target
binskip size fail-target
binbyteat dst subject offset fail-target
binremget dst
binend fail-target
fail reason-const
nop
```

`tuple` reads `count` consecutive registers beginning at `first`, in ascending order; it copies element words without traversing them (D061), so it never faults on term depth -- the `NvMaxtermdepth` ceiling is enforced where a term is copied across a process boundary (`send`, `return` from the root frame, `exit`, `spawn`), compared (`testeq`), or printed. `call`, `tailcall`, and `spawn` consume one argument-tuple register. `tailcall` replaces the current frame with the callee's (same caller, same result destination) and does not count against the frame limit; the compiler uses it for tail calls to other functions (`semantics.md`, "Functions", and D047), so code following it within the same function is unreachable and is not emitted. `spawn` names a statically resolved function constant and writes its new PID. `self` writes the current PID, `makeref` writes a fresh Ref, and `send` asynchronously copies `message` into a self-contained fragment owned by the receiver's mailbox and writes the sent value.

Function constants retain symbolic names in the saved module. Module setup resolves named call targets once. Dispatch uses the cached function index.

`callregs` pushes a normal return frame and passes `count` consecutive caller registers into callee registers X1 through Xcount. X0 starts uninitialized. The verifier checks that the callee begins with an arity test on X0 and the matching ordered tuple projections. Register entry skips those instructions and begins at the next PC, including any constant loads, patterns and guards. Definite-initialization analysis covers both entries. Each argument stays rooted in the caller through any collection or stack growth needed to push the new frame.

For a one-argument `callregs`, the verifier also recognizes two consecutive
patterns after the unpack. An atom returns a small integer constant, and
a tuple of a known arity returns one field. The executor can then write
the result directly to the caller without pushing a frame. For example,
`maps.height` returns zero for the empty map or the height field of a
node. Recognition depends only on the verified instructions. There is
no new opcode or saved metadata.

Including the call and return, the atom path costs four reductions and
the tuple path costs five. The entire path must fit in the remaining
grant and an ordinary frame must fit without growth or collection.
A mismatch runs the original call so later clauses and faults still
work. Tracing, GC stress, collection retries and heap or work limits
also use ordinary dispatch.

The compiler emits this instruction for non-tail calls when every clause of the callee has the same positive arity and it matches the call. Clause patterns and guards still run in source order. Mixed-arity functions keep tuple calls. If the expanded entries exceed a register, instruction, or constant limit, the compiler retries the module with the earlier self-tail-call eligibility rule. Ordinary calls, spawns and external entry points can still use the tuple entry of the same function. Older saved modules run on the updated executor. Reading a saved `callregs` requires the updated VM. [Prime-count measurements](../bench/runs/register-calls/README.md)

For a single comparison in a clause guard, the compiler emits a guarded branch.
A true comparison falls through. A false result or a comparison fault takes the
clause-failure edge. Operands are evaluated left to right. Expressions that emit
code are evaluated inside the ordinary guard handler before the comparison.
Ordering uses the same numeric semantics and quantum-splittable two reductions
as the corresponding ordering branch. A nonnumeric pair fails in one reduction.
Equality and inequality charge term visits, and a traversal limit rejects either
guard. These opcodes require an updated reader; previously saved modules still run.

For a direct numeric ordering condition in an `if`, the compiler evaluates both operands once, left to right, and emits `testlt`, `testle`, `testgt` or `testge`. The instruction falls through on true and jumps to its target on false. It writes no register. It uses the same integer and binary64 ordering as the value-producing comparison, including exact comparison between integers and floats. A nonnumeric operand faults with `badarith` after one reduction.

When an `if` condition combines tests with `and`, each true operand falls through to the next. A false operand branches to the else arm. Ordering and equality operands use direct tests. For an operand of unknown type, the compiler tests for `'true` and validates `'false` on the other path. Any other value faults with `match_fail` before the next operand executes. Bindings introduced by the right operand stay local to that operand. An `and` used as a value still produces a boolean atom. [Foggy Forest measurements](../bench/m31-grid/and-branches/README.md)

A conjunctive clause guard uses the same short-circuit tests within its `guard` region. Only a true result from every operand reaches `guardend` and the clause body. A false or nonboolean operand branches to a shared `fail` inside the guard. A fault while evaluating an operand takes the guard's failure target and clears the active guard, so matching continues with the next clause.

A successful ordering branch costs two reductions. If only one remains in the quantum, the actor yields after comparing and pays for the branch on resumption before executing either arm. Tracing prints the instruction once. Existing saved modules with a separate comparison and atom test still execute. Reading the new opcodes requires an updated VM.

Direct `if` conditions using `==` or `!=` evaluate both operands once, left to right. Most branch with `testeq`. A direct call compared with a tagged literal can use [tagged result equality](#tagged-result-equality). For `!=` its mismatch edge enters the then arm. Two immediate integers can be compared inside the backedge interpreter, charging one traversal visit. Other operands use the existing type-sensitive structural equality and traversal limits. Equality in value position still produces a boolean atom. A general condition also tests for `'false` and faults with `match_fail` for other values.

A direct self-tail call of arity `n` evaluates its arguments left to right and assigns registers 1 through `n` simultaneously. The compiler can also place small integer literals immediately after the arguments in registers that it initializes once, after unpacking the entry tuple. It selects these literals from the arguments of direct self-tail calls, including binary operands and folded negative literals. It also retains a small integer literal on either side of an `if` condition using `==` or `!=` when a branch can return through that self-tail call. The comparison still executes at its original position. This optimization applies to a single-clause function whose direct self-tail calls all have its declared arity. Boxed integer and float loads stay at their evaluation sites.

`recur target count` retains registers 1 through `count`, clears every other frame register and jumps to `target`. The count includes any preserved constants. The verifier requires every retained register to be initialized, and only those registers are available at the jump target. A backedge costs one reduction. The entry loads each cost one reduction when executed.

The interpreter can continue through nonallocating integer, move and control instructions after a backward jump, direct self-tail call, successful register call or non-root return. Register calls still push the callee frame through the ordinary GC and stack-growth checks. A return restores the caller and stores its result first. Fast dispatch then takes its registers and function from the active frame and uses the remaining quantum. At a verified recursive backedge it charges the backedge and offers the remaining budget to the batched loop, including the divisor search. It stops at the quantum boundary or before an instruction requiring the ordinary executor. Both paths charge the same reductions for a given module. Tracing continues to report every instruction. The compiler can put the final arithmetic result directly in its argument slot when all earlier arguments have been evaluated and none still needs the old slot.

After a scheduler yield, fast dispatch can resume at the saved PC when counted loops are enabled and the current function has a verified loop descriptor. The executor charges each instruction against the new quantum. Tracing, pending or retried collection, a deferred branch charge, and an outstanding whole unit of traversal work use ordinary dispatch. [Scheduler re-entry validation](../bench/runs/quantum-reentry/README.md)

`recvbegin` starts at the oldest mailbox message; `recvnext` advances past the current candidate. Both write the candidate (or atom `'undefined`) and a `'true`/`'false` found flag, so both destinations are initialized on every path. Since D064 the candidate is a term referring to the message's mailbox fragment in place, not a copy; `recvtake` consumes the current candidate after compiled pattern tests succeed and adopts its fragment into the process heap, so terms bound from it stay valid.

Binary allocation is subject to the same word budget (`maxheap`) as tuple allocation. A binary's size is bounded by the process heap's word limit, not by a separate byte limit. `recvwait` requires an exhausted scan, changes the process to waiting, and resumes at `retry-target` after a send wakes it. Candidate pattern registers are tentative and are used only on their clause success edge. `exit` terminates the process with the arbitrary term in `reason`; it has no fallthrough.

`recvdeadline` evaluates `duration` once and arms one absolute deadline (D048-D051); `'infinity` arms nothing. `recvwaitdeadline` blocks and resumes at `retry-target` like `recvwait` when no deadline is armed or it has not expired, but falls through to the next instruction, unlike `recvwait`, when the armed deadline has already expired; that fallthrough begins the receive's timeout body.

`guard` enters guard mode (D060): until the matching `guardend`, any fault the executing instruction would raise instead transfers control to `fail-target` and leaves guard mode; `guardend` leaves it normally. Guard mode is one field of the execution state, not a stack, and a quantum boundary inside a guard preserves it. `istype` writes `'true` to `dst` if `src` holds a term of `kind` (an immediate: 0 integer, 1 atom, 2 tuple, 3 pid, 4 ref, 5 binary, 6 float, 7 list, 8 function, the `nvtermkind` numbering in `include/nvvm.h`) and `'false` otherwise; it never faults.

`print` and `eprint` write `value` to host stdout and stderr respectively, rendered by the same term formatting used elsewhere (D053-D057), and write the atom `'ok` to `dst` on success; a write failure faults the process with `io_error` rather than producing a result.

`binalloc` writes a fresh empty binary to `dst` (D076). Construction appends (D077): each append op reads the running binary in `src`, reads the segment, and allocates a fresh self-contained binary holding the old bytes plus the segment, written to `dst`; each append is a separate GC-safe unit, so a construction is a chain of copies rather than an in-place fill. `binappint` appends the encoding of the integer in `value`; `binappbin` appends `size` bytes of `bin`; `binappend` appends all of `bin`'s bytes. `width-flags` is `(width<<2)|flags`: width is a byte count, 1, 2, 4 or 8, flag bit 0 signed, bit 1 little-endian, defaulting to unsigned big-endian (D078). A non-binary `src` or segment operand, or a `binappbin` `size` that is negative or larger than `bin`, faults `bad_binary`; a non-integer `value` or `size` faults `badarith`; a `value` outside the width's signed or unsigned range faults `overflow` (D079). The result size is computed from the operand registers and reserved before the instruction runs, so a collection may happen first and the instruction re-executes from a clean state (D079); an append that cannot allocate faults `system_limit` or `out_of_memory`.

For the exact pattern `<<_:offset/binary, byte:8, _/binary>>`, an already-bound `offset` and a fresh `byte` let the compiler emit one `binbyteat`. The instruction reads both inputs before writing its destination, so `dst` may alias either input. The subject must be a binary and the offset must be an integer in the range `0 <= offset < byte length`. Success writes the unsigned byte (0 through 255). A mismatch branches to `fail-target` and preserves the destination. Both paths leave the active binary-pattern subject and cursor intact. The instruction takes one reduction and allocates no heap object. Recompile to use it. A module containing `binbyteat` requires an executor that recognizes the instruction.

In other binary patterns, a sized wildcard such as `_:offset/binary` compiles to `binskip`. It reads the size register and advances the binary cursor only when the size is an integer from zero through the remaining byte count, inclusive. A mismatch branches with the cursor intact. Success requires no heap reservation or destination register. Named segments still extract a binary, and existing saved modules retain their extraction behavior. Recompile source to obtain the skip. Saved modules containing `binskip` require a VM that recognizes it.

Matching walks a subject binary (D077): `bintestbinary` jumps to `fail-target` if `src` is not a binary, otherwise records `src` as the match subject and sets the byte position to 0. `binintget` decodes `width` bytes at the position into an integer written to `dst`; `binbinget` extracts `size` bytes into a fresh binary written to `dst`; `binremget` takes all remaining bytes, possibly zero, into `dst`; all three advance the position. `binintget` and `binbinget` jump to `fail-target` on a mismatch -- fewer bytes than needed, or for `binbinget` a non-integer, negative or too-large `size` -- and `binend` jumps to `fail-target` unless every byte was consumed. Mismatches are clause failures, never faults; the only matching faults are a segment copy that cannot allocate (`system_limit`/`out_of_memory`) and `bad_binary` when a matching op runs with no valid subject. The verifier does not track the subject across instructions, so the executor checks it on every matching op; only malformed bytecode reaches that fault. Each matching allocation is reserved before the instruction runs like a construction's (D079).

Process and I/O instructions fault with `bad_process_context` outside a scheduler host (or any host that does not install the corresponding callback). Integer arithmetic uses checked 64-bit semantics. A float operand selects binary64 arithmetic for addition, subtraction, multiplication and division. Remainder requires integers. Ordering accepts all numeric pairs and writes atom `'true` or `'false`. All targets are absolute instruction indices in the current function.

## Reduction accounting

[Trace a call and interpret scheduler statistics](reductions.md).
D030 assigns a base charge of one reduction to an instruction. A
successful combined ordering test and branch pays for both operations.
The executor can defer the second charge across a quantum boundary.
Optimized paths account for the bytecode work they commit. A collection
request before an instruction leaves its PC and charge unchanged.

D080 also tracks term visits per actor. Examples include `testeq`,
`termcmp`, `print`, `eprint` and copying arguments for `spawn`.
At the normal instruction boundary the interpreter adds one reduction
per eight visits (`NvWorkunit`) and retains the remainder. This can
take a dispatch past its nominal budget. A `send` pays the instruction
charge. Its fragment copy is bounded by message size and adds no
traversal charge.

`-w visits` limits a single counted traversal independently of scheduling.
Exceeding the limit normally faults `system_limit`. Guards retain their
failure semantics. In the current executor a terminal result or exit
copy checks this limit but returns before the visit counter is drained.
Consequently `-s` includes the terminating instruction but no additional
reductions for those final visits.

## Verification

The verifier checks limits, opcode and operand kinds, register and constant ranges, constant types, control-flow targets, function-name constants, reachable fallthrough, and definite register initialization across control-flow joins.

D071 additionally verifies guard regions before register-flow analysis, including unreachable instructions. `guard`/`guardend` pairs are lexical and non-nested. Only value operations (`loadk`, `move`, `tuple`, `getelem`, `listnil`, `cons`, `listget`), arithmetic and comparisons, pattern tests, `istype`, `nop`, jumps within the region, explicit `fail`, and the closing `guardend` are permitted inside. In particular, no call, tail call, return, process instruction, or I/O instruction may run with guard mode active; the binary opcodes are rejected inside a region as well (D079).

Every ordinary branch preserves the active guard identity. Only falling through `guard` enters its body, and only falling through `guardend` leaves it normally. Branches within a guard may target its own `guardend`; branches from outside may target the `guard` instruction or skip the entire region, but must not enter its body or close. A guard's exceptional failure target must be outside every active region; it may be another `guard` instruction. Loops entirely within a region are permitted in raw bytecode. These checks protect the execution-wide failure target from being carried into another frame and keep the failure edges used by register-flow analysis sound.

`loadk`, `move`, `tuple`, `call`, `callregs`, `closure`, `apply`, `getelem`, arithmetic, ordering, `self`, `makeref`, `send`, `spawn`, `monitor`, `spawn_monitor`, `demonitor`, `print`, `eprint`, `istype`, `binalloc`, `binappint`, `binappbin`, `binappend`, `binbyteat`, `binintget`, `binbinget`, and `binremget` initialize their destination. `binbyteat`, `binintget` and `binbinget` write their destination only on their fallthrough, so their fail-target edge carries the state from before the instruction. `guard` has two successors, its fallthrough and its fail target; one edge from the `guard` itself is sufficient for definite initialization because registers are only ever set, so the set live at the `guard` is a subset of the set live at any instruction in the guarded region. `recvbegin` and `recvnext` initialize both distinct destination registers. `send` reads its PID and message registers; `spawn` reads its argument-tuple register; `exit` reads its reason register; `print` and `eprint` read their value register. Tests read their inputs and branch to the next instruction on success or the explicit failure target on failure. `recvwait` transfers to its retry target after wakeup; `recvwaitdeadline` has two successors, its retry target and its ordinary fallthrough into the timeout body, and both are checked. `recur`, `jump`, `recvwait`, `return`, `tailcall`, `tailapply`, `exit`, and `fail` have no fallthrough. `istype`'s kind operand must name a real term kind.

Tuple entry initializes X0 with the semantic argument tuple; all other X registers begin uninitialized. On ordinary tuple entry, `call` and `tailcall` place the argument tuple in the callee's X0. A [verified four-argument tail call](#four-argument-tail-calls) can enter directly with X1 through X4 initialized. All initialized X registers are conservatively roots at call and allocation safe points.

## Local monitoring (D092)

`monitor dst pid` reads an initialized PID register, registers the executing process as watcher and writes the fresh Ref to dst. The instruction reserves three heap words for the Ref before invoking the scheduler. It is forbidden in guards and faults `bad_process_context` under standalone execution.

`spawn_monitor dst function-const args` reads the argument register and writes a two-element PID/Ref tuple. The VM reserves six heap words and invokes one atomic scheduler operation (D093). The verifier applies spawn's operand and initialization checks and forbids the instruction in guards. Standalone execution faults `bad_process_context`.

`demonitor dst ref` reads an initialized Ref register and writes the boolean cancellation result to dst. It requires a scheduler host, consumes one ordinary instruction reduction and is forbidden in guards. See D094 for the race with target exit.

M16 permits `module.function` in function declarations and function constants. Each component uses the existing identifier grammar. Atom constants keep the original grammar. The artifact contains all imported code.

## Execution deadlines

`arm_deadline dst ns` reads an initialized duration register, reserves
three heap words for a fresh Ref and writes it to dst. The host arms
the cutoff only after allocating the Ref. `clear_deadline dst key` reads
an initialized Ref register and writes a boolean. Each instruction costs
one reduction, requires a scheduler host and is forbidden in guards.
The verifier checks both operands. The opcode numbers are appended.
Rebuild the compiler and executor together before using new images.

Scheduler expiry runs after a pending collection has joined and before
entering bytecode or native code. It consumes no instruction and cannot
be redirected to a guard failure branch. See [D109](decisions.md#d109---actor-execution-deadlines)
and [execution deadlines](semantics.md#execution-deadlines).

## Counted integer loops

During verification the runtime recognizes a continuing arm guarded by an integer upper bound and ending in direct self-recursion. The current engine handles unit-increment loops that accumulate the index or the index squared modulo an invariant divisor. The descriptor records verified register roles and the loop header. Only scratch registers discarded by the backedge can serve as temporaries.

The scheduler executes complete small-integer iterations within the remaining quantum. The sum costs six reductions per iteration and the squared residue costs eight. At the header it restores exactly the registers produced by recur. Partial iterations, unsupported values and arithmetic that may require boxing return to instruction dispatch. Tracing retains individual instructions. The assembly format is unchanged. Set nervous_disableloops=1 for a scheduler-backed CLI comparison with ordinary dispatch.

### Searches with an early exit

The verifier also recognizes two unit-increment searches in a single frame. In the divisor search, the loop continues while `i*i <= limit` and `limit % i != target`. In the square-threshold search, it continues while `i <= limit` and `i*i < threshold`. The verifier follows only the continuing path from the loop header to `recur`. It checks the register operands and branch targets, verifies that temporary results are discarded by the backedge, and requires the limit, comparison value and step to survive it. Function names and particular return values play no part in recognition.

When the limit and the target remainder have different parity, an even divisor cannot match. The executor can then check a pair of consecutive divisors using the odd divisor alone. It requires both squares to be within the limit and enough budget for both iterations. Advancing the pair charges both iterations and both equality visits. A possible match or a boundary falls through to the single-divisor check. [Divisor-search measurements](../bench/runs/divisor-pairs/README.md)

The executor batches complete iterations for nonnegative small-integer indices in the safe squaring range and a step of one. The divisor must be nonzero. Each continuing iteration costs seven reductions. The divisor equality also contributes one term visit, including its ordinary extra reduction when the visit counter fills. At a batch boundary the executor writes the index and clears the same scratch slots as `recur`. Ordinary bytecode executes both exit arms and any partial iteration, including any boxing or fault. The existing tracing and `nervous_disableloops` controls apply. [Benchmarks and validation](../bench/runs/early-exit/README.md)

## Joining binary chunks

`binary_join(parts)` compiles to `binjoin dst parts`. Pass a proper list of binaries or a chain of `${binary, rest}` pairs ending in `'end`. The result concatenates the chunks in traversal order. The empty chain produces an empty binary. The VM validates the entire chain and reserves space for one result before copying bytes. A malformed chain faults with `bad_binary`. The usual binary size and heap limits apply.

## List instructions

| Instruction | Effect |
|---|---|
| `listnil dst` | Write the empty list. |
| `cons dst head tail` | Prepend the value in `head` to the list in `tail`. A non-list tail faults with `bad_list`. |
| `testlist src width fail-target` | Fall through for the requested list shape. Width 0 matches empty and 2 matches a head and tail. Otherwise branch to the target. |
| `listget dst src index` | Read the head (0) or tail (1) of a nonempty list. An incompatible source faults with `bad_list`. |

The verifier checks register initialization, indices, widths and branch destinations. Construction reserves heap space before changing the destination register. `binjoin` charges a visit for each cell of a list of chunks.

## Collection order (D107)

`termcmp dst left right` requires three valid register numbers and two
initialized sources. It stores the small integer result of
[term_compare](semantics.md#collection-order) and advances to the next
instruction. The comparison allocates nothing and charges visited terms
like equality. Depth or work exhaustion faults `system_limit`. A list
tail advances without incrementing depth. This instruction is forbidden
inside a guard region. Existing bytecode remains valid. Modules containing
`termcmp` require an M43 or newer executor.

## Hash map instructions

All four instructions take a destination and an initialized contiguous
register range. The verifier checks the exact count, bounds and defined
inputs and excludes these operations from guards. Previous images remain
valid. The new opcodes need an executor with hash map support.

- `hput` takes a root, key and value and returns an updated root.
- `hget` takes a root and key and returns a private pair on a hit or
  `'false` on a miss. The library converts this to its public result.
- `hremove` takes a root and key and returns a root.
- `hslot` reads a tuple and a zero-based small integer index. Outside the
  tuple it returns `'false`. The interpreter and the optional JIT both
  check bounds before loading. The fold uses the sentinel after the last
  child. A malformed node encountered on a checked path can fault
  `bad_hamt`.

The implementation names `hamt_put`, `hamt_get`, `hamt_remove` and
`hamt_slot` are reserved. A single unguarded wrapper forwarding distinct
arguments unchanged can lower to the same instruction. Application code
should use [hashmap](collections.md#unordered-hash-maps).

The executor plans an update before reserving one contiguous allocation.
A GC retry reconstructs the path from moved register roots. The work
counter charges visits, eight-byte chunks of hashed binary or atom data,
and words written for the new path. Charges drain at the instruction
boundary. One large key can exceed a dispatch budget. The traversal limit
`-w` and heap limit `-H` can fault `system_limit`. A 65,536-term expansion
budget bounds structural hashing of shared keys. Full comparison resolves
any ties, including those caused by this budget.

## Tagged result equality

`eqpair r tag literal` replaces register `r` with the boolean result of structural equality against a two-element tuple. The first constant must be an atom and the second a small integer. The verifier requires an initialized input register. The compiler emits this instruction for a direct function call on the left of `==` and a matching literal tuple on the right. Other equality expressions retain their ordinary lowering.

When a callee constructs a two-element tuple and immediately returns it to that comparison, the executor can compare the two fields before allocating the tuple. It checks the actual return destination, including across tail calls. Ordinary callers still receive the tuple. The combined step charges all three instructions and the usual structural-equality visits. It requires enough remaining quantum for all three instructions. Tracing, forced GC and outstanding allocation retries use single-instruction dispatch.

## Function values

`closure dst function-const first count` captures a contiguous register
range. Its function constant names a linked function or a lifted
`$lambdaN` entry. M43 appends boxed kind 7 and `istype` kind 8. The first
body word is a small integer combining a load generation and a 16-bit
function index. Remaining words are captured terms in binding order.
No executable addresses are serialized.

`apply dst function-reg first count` reads a function and an argument
range, then pushes a frame. `tailapply function-reg first count` replaces
the frame. The ordinary entry starts at PC 0 with captures followed by
explicit arguments in the X0 tuple. The verifier checks register ranges,
definite initialization and constant kinds. All three instructions are
forbidden inside guards. Each costs one reduction. Images containing
these instructions require an executor with function value support.

### Indirect register entry

The saved instructions and reduction counts stay the same. The verifier
derives an optional second entry from a leading `testarity 0 N fail` and
the N ordered `getelem` instructions unpacking X0 into X1 through XN.
It checks the additional control-flow edge starting at PC N+1 with
only those registers initialized. A valid function needing X0 on that
path keeps ordinary tuple dispatch. A direct `callregs` still requires
a valid register entry.

On a generation and arity match, the interpreter can move the inputs
straight into X1 through XN. It charges one for the call plus N+1 for
the skipped instructions. If the remaining budget cannot cover those
instructions, the executor builds the tuple and may yield partway through
the prologue. Tracing, forced GC, an allocation retry, explicit heap
and traversal limits also use tuple dispatch. A wrong arity goes through
normal clause selection. Calling a stale or non-function term still
faults `bad_function`.

Stack growth is checked before either path commits. The executor
reacquires the caller's register window after growth. For `tailapply`,
it moves overlapping arguments before installing captures or clearing
scratch slots. A collection before the call retains the original
function and arguments and reserves space for a tuple on retry, even
if the initial grant allowed register entry. After entry the frame roots
keep all live terms. [Guarded native callbacks](../tools/jit/README.md#guarded-callbacks)
can eliminate a frame for a small leaf while charging the same work.
A direct `callregs` to such a leaf continues to skip the prologue and its
charges.

### Four-argument tail calls

When a four-element `tuple` is immediately followed by a static
`tailcall` consuming its destination, either executor can use the
verified register entry above. The target must unpack exactly four
arguments and be safe to enter at PC 5 without X0. The executor moves
the four arguments into X1 through X4 before clearing X0 and the new
frame's scratch registers. Overlap is allowed. The caller and result
destination stay in place. The new frame roots the live arguments
across a moving collection.

The whole sequence costs seven reductions (tuple, tail call, arity
test and four projections). With a smaller grant the executor runs
the original instructions and may yield inside the prologue. Stack
growth, tracing, forced collection, allocation retries and explicit
heap or traversal limits also keep tuple dispatch. The saved bytecode
and scheduler quantum are unchanged.

[Regression checks](../tests/jit/tail4.rc) cover grants of one through
seven reductions, moving GC and peer progress on a single scheduler.
