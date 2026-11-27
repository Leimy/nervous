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

## Instructions

```text
loadk dst const
move dst src
tuple dst first count
jump target
call dst function-const args
tailcall function-const args
return src
testatom src atom-const fail-target
testint src int-const fail-target
testeq left right fail-target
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
binremget dst
binend fail-target
fail reason-const
nop
```

`tuple` reads `count` consecutive registers beginning at `first`, in ascending order; it copies element words without traversing them (D061), so it never faults on term depth -- the `NvMaxtermdepth` ceiling is enforced where a term is copied across a process boundary (`send`, `return` from the root frame, `exit`, `spawn`), compared (`testeq`), or printed. `call`, `tailcall`, and `spawn` consume one argument-tuple register. `tailcall` replaces the current frame with the callee's (same caller, same result destination) and does not count against the frame limit; the compiler emits it for every source call in tail position (`semantics.md`, "Functions", and D047), so code following it within the same function is unreachable and is not emitted. `spawn` names a statically resolved function constant and writes its new PID. `self` writes the current PID, `makeref` writes a fresh Ref, and `send` asynchronously copies `message` into a self-contained fragment owned by the receiver's mailbox and writes the sent value.

`recvbegin` starts at the oldest mailbox message; `recvnext` advances past the current candidate. Both write the candidate (or atom `'undefined`) and a `'true`/`'false` found flag, so both destinations are initialized on every path. Since D064 the candidate is a term referring to the message's mailbox fragment in place, not a copy; `recvtake` consumes the current candidate after compiled pattern tests succeed and adopts its fragment into the process heap, so terms bound from it stay valid.

Binary allocation is subject to the same word budget (`maxheap`) as tuple allocation. A binary's size is bounded by the process heap's word limit, not by a separate byte limit. `recvwait` requires an exhausted scan, changes the process to waiting, and resumes at `retry-target` after a send wakes it. Candidate pattern registers are tentative and are used only on their clause success edge. `exit` terminates the process with the arbitrary term in `reason`; it has no fallthrough.

`recvdeadline` evaluates `duration` once and arms one absolute deadline (D048-D051); `'infinity` arms nothing. `recvwaitdeadline` blocks and resumes at `retry-target` like `recvwait` when no deadline is armed or it has not expired, but falls through to the next instruction, unlike `recvwait`, when the armed deadline has already expired; that fallthrough begins the receive's timeout body.

`guard` enters guard mode (D060): until the matching `guardend`, any fault the executing instruction would raise instead transfers control to `fail-target` and leaves guard mode; `guardend` leaves it normally. Guard mode is one field of the execution state, not a stack, and a quantum boundary inside a guard preserves it. `istype` writes `'true` to `dst` if `src` holds a term of `kind` (an immediate: 0 integer, 1 atom, 2 tuple, 3 pid, 4 ref, 5 binary, the `nvtermkind` numbering in `include/nvvm.h`) and `'false` otherwise; it never faults.

`print` and `eprint` write `value` to host stdout and stderr respectively, rendered by the same term formatting used elsewhere (D053-D057), and write the atom `'ok` to `dst` on success; a write failure faults the process with `io_error` rather than producing a result.

`binalloc` writes a fresh empty binary to `dst` (D076). Construction appends (D077): each append op reads the running binary in `src`, reads the segment, and allocates a fresh self-contained binary holding the old bytes plus the segment, written to `dst`; each append is a separate GC-safe unit, so a construction is a chain of copies rather than an in-place fill. `binappint` appends the encoding of the integer in `value`; `binappbin` appends `size` bytes of `bin`; `binappend` appends all of `bin`'s bytes. `width-flags` is `(width<<2)|flags`: width is a byte count, 1, 2, 4 or 8, flag bit 0 signed, bit 1 little-endian, defaulting to unsigned big-endian (D078). A non-binary `src` or segment operand, or a `binappbin` `size` that is negative or larger than `bin`, faults `bad_binary`; a non-integer `value` or `size` faults `badarith`; a `value` outside the width's signed or unsigned range faults `overflow` (D079). The result size is computed from the operand registers and reserved before the instruction runs, so a collection may happen first and the instruction re-executes from a clean state (D079); an append that cannot allocate faults `system_limit` or `out_of_memory`.

Matching walks a subject binary (D077): `bintestbinary` jumps to `fail-target` if `src` is not a binary, otherwise records `src` as the match subject and sets the byte position to 0. `binintget` decodes `width` bytes at the position into an integer written to `dst`; `binbinget` extracts `size` bytes into a fresh binary written to `dst`; `binremget` takes all remaining bytes, possibly zero, into `dst`; all three advance the position. `binintget` and `binbinget` jump to `fail-target` on a mismatch -- fewer bytes than needed, or for `binbinget` a non-integer, negative or too-large `size` -- and `binend` jumps to `fail-target` unless every byte was consumed. Mismatches are clause failures, never faults; the only matching faults are a segment copy that cannot allocate (`system_limit`/`out_of_memory`) and `bad_binary` when a matching op runs with no valid subject. The verifier does not track the subject across instructions, so the executor checks it on every matching op; only malformed bytecode reaches that fault. Each matching allocation is reserved before the instruction runs like a construction's (D079).

Process and I/O instructions fault with `bad_process_context` outside a scheduler host (or any host that does not install the corresponding callback). Arithmetic operands must be integers and use checked 64-bit semantics. Ordering is defined for integers and writes atom `'true` or `'false`. All targets are absolute instruction indices in the current function.

Reduction accounting (D030, amended by D080). Every dispatched instruction consumes one reduction. Instructions that traverse a term -- `testeq` (structural equality), `print`/`eprint` (formatting), `return` from the root frame and `exit` (the result/reason fragment copy), and `spawn` (the argument copy into the child heap) -- additionally consume one reduction per `NvWorkunit` (8) nodes visited, whole units charged after the instruction with the remainder carried to the next. A traversal over an independently built shared graph visits exponentially many nodes for linearly many objects, so this is what lets a quantum bound such an instruction's share of the scheduler; the count is exact and deterministic, not timed. `send` is not charged: its copy is already bounded by `maxmessage`. A host may also install a per-traversal visit ceiling (`nvschedsetworklimit`, `nervous -w`); a traversal that would exceed it faults `system_limit` having allocated nothing (`print` first emits a `<limit>` marker and closes the value so output stays well-formed), exactly as the `NvMaxtermdepth` ceiling does.

## Verification

The verifier checks limits, opcode and operand kinds, register and constant ranges, constant types, control-flow targets, function-name constants, reachable fallthrough, and definite register initialization across control-flow joins.

D071 additionally verifies guard regions before register-flow analysis, including unreachable instructions. `guard`/`guardend` pairs are lexical and non-nested. Only value operations (`loadk`, `move`, `tuple`, `getelem`), arithmetic and comparisons, pattern tests, `istype`, `nop`, jumps within the region, explicit `fail`, and the closing `guardend` are permitted inside. In particular, no call, tail call, return, process instruction, or I/O instruction may run with guard mode active; the binary opcodes are rejected inside a region as well (D079).

Every ordinary branch preserves the active guard identity. Only falling through `guard` enters its body, and only falling through `guardend` leaves it normally. Branches within a guard may target its own `guardend`; branches from outside may target the `guard` instruction or skip the entire region, but must not enter its body or close. A guard's exceptional failure target must be outside every active region; it may be another `guard` instruction. Loops entirely within a region are permitted in raw bytecode. These checks protect the execution-wide failure target from being carried into another frame and keep the failure edges used by register-flow analysis sound.

`loadk`, `move`, `tuple`, `call`, `getelem`, arithmetic, ordering, `self`, `makeref`, `send`, `spawn`, `monitor`, `spawn_monitor`, `demonitor`, `print`, `eprint`, `istype`, `binalloc`, `binappint`, `binappbin`, `binappend`, `binintget`, `binbinget`, and `binremget` initialize their destination. `binintget` and `binbinget` write their destination only on their fallthrough, so their fail-target edge carries the state from before the instruction. `guard` has two successors, its fallthrough and its fail target; one edge from the `guard` itself is sufficient for definite initialization because registers are only ever set, so the set live at the `guard` is a subset of the set live at any instruction in the guarded region. `recvbegin` and `recvnext` initialize both distinct destination registers. `send` reads its PID and message registers; `spawn` reads its argument-tuple register; `exit` reads its reason register; `print` and `eprint` read their value register. Tests read their inputs and branch to the next instruction on success or the explicit failure target on failure. `recvwait` transfers to its retry target after wakeup; `recvwaitdeadline` has two successors, its retry target and its ordinary fallthrough into the timeout body, and both are checked. `jump`, `recvwait`, `return`, `tailcall`, `exit`, and `fail` have no fallthrough. `istype`'s kind operand must name a real term kind.

Function entry initializes X0 with the semantic argument tuple; all other X registers begin uninitialized. Calls and tail calls place their argument-tuple register in the callee's X0. All initialized X registers are conservatively roots at call and allocation safe points.

## Local monitoring (D092)

`monitor dst pid` reads an initialized PID register, registers the executing process as watcher and writes the fresh Ref to dst. The instruction reserves three heap words for the Ref before invoking the scheduler. It is forbidden in guards and faults `bad_process_context` under standalone execution.

`spawn_monitor dst function-const args` reads the argument register and writes a two-element PID/Ref tuple. The VM reserves six heap words and invokes one atomic scheduler operation (D093). The verifier applies spawn's operand and initialization checks and forbids the instruction in guards. Standalone execution faults `bad_process_context`.

`demonitor dst ref` reads an initialized Ref register and writes the boolean cancellation result to dst. It requires a scheduler host, consumes one ordinary instruction reduction and is forbidden in guards. See D094 for the race with target exit.

M16 permits `module.function` in function declarations and function constants. Each component uses the existing identifier grammar. Atom constants keep the original grammar. The artifact contains all imported code.
