# Early Semantic Contract

This is the compact normative contract for the initial implementation sequence; `decisions.md` records the reasoning behind each rule and wins on any conflict. The [original language rationale](history/language-semantics.md) records the early design.

## Values in the early subset

The implemented subset contains:

- checked 64-bit integers and finite binary64 floats (D007, D061, D105);
- interned atoms (D062);
- exact tuples, written `${a, b}`;
- immutable proper lists, written `[]`, `[a, b]` or `[head | tail]` (D106);
- binaries, written `<<...>>` (milestone 09, D076-D079; see "Binaries" below);
- opaque PIDs and Refs (D038)
- named function values and lexical closures (D108).

Ordered maps, [unordered hash maps](collections.md#unordered-hash-maps) and sets are [library values](collections.md#maps). Map literals, `@` whole-value binding, transparent forwarding of arbitrary PIDs, links, and catch semantics are deferred.

Remote actors are reached through local proxies. Named nodes can share a connection, register services and monitor exported actors. [Distribution](distribution.md)

## Character literals

In current source, a dollar sign followed by one UTF-8 character denotes its integer code point. For example, `$r` is 114 and `$λ` is 955. Character literals work in function heads, guards, expressions, and binary segments. `<<$r:8, rest/binary>>` matches a byte and binds the remaining bytes. To match the UTF-8 encoding of a multibyte character, use a binary string pattern such as `"λ"`.

Use `$\n`, `$\r`, `$\t`, `$\s`, and `$\\` for newline, carriage return, tab, space, and backslash. `$\xHH` takes exactly two hexadecimal digits. `$\{` denotes the opening brace because `${` opens a tuple. `$$` denotes the dollar sign.

## Floating point

Write a decimal point with digits on both sides, an exponent, or both: `1.25`, `1e3`, `2.5E-2`. Mixed `+`, `-`, `*` and `/` convert integers to binary64. For example, `5 / 2` gives `2` and `5 / 2.0` gives `2.5`. Remainder requires two integers. Overflow faults `overflow` and a zero divisor of either sign faults `divide_by_zero`. Underflow can yield a subnormal or signed zero.

Equality and literal patterns preserve type: `1 == 1.0` is false. Positive and negative float zero match each other. Ordering compares numbers across kinds, including integers above the binary64 exact-integer range. Use `is_float(x)` in guards. Float values can be sent, matched, collected, printed, and passed as command-line arguments.

`float_bits(x)` returns the signed 64-bit integer with the same bits as the float. `bits_float(i)` reconstructs a finite float from those bits. The distributed codec uses tag 12 and eight big-endian bytes. Both peers must support this tag to exchange floats. Other wire tags retain their encodings.

## Collection order

`term_compare(a, b)` returns the integer `-1`, `0` or `1`. Zero means
exactly `a == b` for completed comparisons. Both operands are evaluated
once from left to right. The intrinsic is unavailable in clause guards.
The existing ordering operators still require numbers. Hash maps use exact
key equality and leave iteration order unspecified. Their physical tuple
layout is private. Use `hashmap.equal` to compare their contents.

1. Numbers compare by numeric value without rounding integers to doubles.
   An integer precedes a float of equal numeric value. Signed float zeroes
   compare equal.
2. Atoms compare by the bytes of their names.
3. References, then functions, then PIDs. References and PIDs compare
   by opaque identity. Functions compare by capture count, local code
   identity and then captured values in binding order.
   Do not infer time, creation order or a portable encoding from this.
4. Tuples compare by arity first, then by fields from left to right.
5. Lists compare lexicographically by element. A shorter equal prefix
   comes first.
6. Binaries compare lexicographically by unsigned byte value.

As in equality, the depth and per-traversal work limits can fault
`system_limit`. [Using maps and sets](collections.md#maps)

## Variables and scope

Variables are single-assignment. `_` never binds. An already-bound variable in a pattern compares for equality.

Pattern bindings are transactional: no new binding becomes visible unless the complete pattern and guard succeed.

A function clause is one lexical scope. Nested blocks do not permit shadowing or rebinding. Bindings introduced by a `match` or receive clause, or inside an `if` branch, are local to that clause body or branch and do not escape it.

## Matching and clauses

Tuple and list patterns match exact shapes. A list pattern such as `[a, b | rest]` accepts and binds the remaining list after its prefix (D001, D106). Binary patterns consume the complete binary unless they contain a final remainder segment.

Clauses are ordered. Exact arity makes clauses of different tuple arities disjoint, but patterns of the same arity may overlap and retain source-order behavior.

A function, `match`, or `receive` clause may carry a guard: `fn f(x) when x > 0 { ... }`, `pattern when guard => body`. The guard is evaluated after the pattern has matched and bound its variables and before the clause is selected; the clause is selected only if the guard yields exactly `'true`. A guard that yields `'false` or any non-boolean, or that faults for any reason (`badarith` on a nonnumeric operand, `divide_by_zero`, `overflow`, ...), makes the clause fail like a pattern mismatch: the next clause is tried, and in a `receive` the candidate stays in the mailbox. A guard can never terminate the process. Guard expressions are restricted to literals, variables, tuple and list construction, the operators, and the type tests `is_float`, `is_int`, `is_atom`, `is_tuple`, `is_list`, `is_pid`, `is_ref`, `is_binary`, `is_function`. A guard may not contain calls, bindings, blocks, `match`, `receive`, `if`, binary aggregates, or any process or I/O form; each is a compile error (D060, D079). The type tests are also ordinary expressions usable anywhere. A negative numeric literal is a pattern.

A direct failed match exits the current process abnormally.

## Functions

An unqualified function name resolves within its source unit or to an intrinsic. A direct import exposes exported functions under the module name (D098). Every function receives one semantic argument tuple, so clauses of different tuple arities may coexist. A conventional call `f(a, b)` supplies `${a, b}`; the compiler may avoid materializing that tuple when unobservable.

A function is written as one or more adjacent declarations `fn name(pattern, ...) { ... }`; each declaration is one clause and the clauses are tried in source order (D058). A non-adjacent redeclaration is a duplicate-function error. `fn main() { ... }` is an ordinary clause with an empty head, so it faults `function_clause` when called with arguments.

`spawn worker(args...)` names a statically resolved function and evaluates its arguments left to right; they form the child's semantic argument tuple.

A call in tail position is a proper tail call: it replaces the caller's frame rather than pushing a new one, so it does not count against the frame limit and self-recursion in tail position runs in constant frame depth. Tail position is the final expression of a function clause body, the final expression of a block that is itself in tail position, and every branch of an `if`, every clause body of a `match` or `receive`, and the `after` body of a `receive`, when that construct is itself in tail position. Anything that still needs the call's value afterwards -- a binding `x = f()`, a send `pid ! f()`, an operator operand, a tuple element, an `exit f()` -- is not a tail call. This is what makes an Erlang-style message loop (`fn loop(s) { receive { m => loop(s2); } }`) and a generator that recurses once per element viable under the bounded frame limit.

### Function values

`fn twice` refers to all clauses of the named function. `fn lists.reverse`
requires the same direct import and export as a qualified static call.
Intrinsic names cannot be taken as values. Wrap one in an anonymous
function such as `fn(x) { is_int(x) }`.

An expression `fn(x) { x + n }` creates a single-clause closure over
the current value of `n`. The head accepts the usual patterns and an
optional `when` guard. Parameter bindings are fresh and shadow outer
names. Other outer bindings referenced by the body, guard or nested
closures are captured by value. Body patterns test captured bindings
using the usual single-assignment rules. `self` refers to the actor
executing the body. Bind `parent = self` outside it to capture a PID.

`f.(a, b)` calls a value. Evaluate the callee once, then its arguments
from left to right. Static `f(a, b)` still resolves the name at compile
time. An indirect call on a non-function faults `bad_function`. If no
clause matches, including on wrong arity, it faults `function_clause`.
An indirect tail call replaces the current frame. A guard may use
`is_function(x)` but cannot create or invoke a function.

Functions print as `<function>`. Two are equal when they name the same
local code and have equal captures. Distinct anonymous sites are
different even with identical bodies. Functions can travel through
local spawn arguments and messages within one code image. They have
no distributed encoding. An interactive `:load` starts a new generation.
Calling an old binding from the new generation faults `bad_function`.

[Callbacks on lists](collections.md#list-callbacks) · [D108](decisions.md#d108---function-values)

## Expressions

Blocks are expression-valued. Semicolons separate expressions; a trailing semicolon does not change the block value, and a semicolon is optional after a block-like expression (`{...}`, `match`, `receive`, `if`), which is terminated by its own closing brace. `match` and `receive` clauses follow the same rule: `pattern => expr;` or `pattern => { ... }`.

There is no general truthiness. The ordinary atoms `'true` and `'false` are boolean results. `if cond { a } else { b }` requires `cond` to be exactly `'true` or `'false` and faults `match_fail` otherwise; `else if` chains, and an `if` with no `else` yields `'ok`. Branch bindings are local to the branch. `==` and `!=` are D028 structural equality.

`and`, `or`, and `not` are the boolean operators and follow the same rule as `if`: every operand must be exactly `'true` or `'false`, and anything else faults `match_fail`. `and` and `or` short-circuit -- the right operand is evaluated only when the left one does not decide the result -- so a binding made inside a right operand exists on only one path and is local to that operand, as an `if` branch's bindings are. Unary `-` negates a number. Negating the minimum integer faults `overflow`. Unary `+` preserves its numeric operand. Both operators fault `badarith` on other kinds.

Calls, aggregate elements, and operator operands evaluate left to right. Binding `=` and send `!` are the two lowest-precedence operators and associate to the right; everything else associates to the left.

## Processes and messages

Nervous processes are lightweight VM processes, not Plan 9 processes or libthread threads. They are executed by one or more schedulers, each a Plan 9 proc sharing the runtime's memory (`nervous -p N`, D070, D081-D089). A program cannot observe which scheduler runs it, how many there are, or when a process moves between them: every rule in this section holds identically at N=1 and at N>1, and single-scheduler execution is the same code with N=1, not a separate mode (D087). At every instant exactly one scheduler owns a process; a running process never moves, and a waiting process stays with the scheduler that owns it until it is woken there (D083).

An actor can yield in the middle of a computation without an explicit
receive. The scheduler budgets work in reductions. Calls and callbacks
share the running actor's budget. A runnable actor that exhausts it
rejoins the queue with its progress saved. [Reductions and scheduling](reductions.md)

Send is asynchronous. Ordinary message terms are copied into a self-contained mailbox fragment; no mailbox points into the sender's private heap.

Mailbox and message limits are word counts of the copied fragment, checked all-or-nothing during the copy (D064, D066). They are implementation budgets, not language-visible term sizes.

Messages from one sender to one receiver arrive in the sender's program order; messages from different senders have no relative order (D036). This holds across schedulers: a send appends to the receiver's mailbox under the lock protecting that receiver, and one sender is one process, so its sends are serialized by its own execution (D081).

A system in which no process is runnable, no receive deadline is armed, and no collection is in flight is deadlocked, and the `-r` command reports it as such (D046). With several schedulers this is decided exactly, never guessed: the last scheduler to go idle declares it under the same lock every wake takes (D085).

Send is written `pid ! message` and returns the sent value, so `a ! b ! m` delivers `m` to `b` and then to `a`. Sending to a dead or stale PID drops the message and still returns it. `self` is the current PID, `mkref` is a fresh opaque unique Ref, and `exit reason` terminates the current process with an arbitrary reason term. These are keywords, not calls (D058).

Selective receive is written `receive { pattern => body; ... }`. It scans messages oldest-first and clauses in source order for each candidate, consumes the first selected candidate before evaluating its body, and preserves all unmatched messages in order. If no candidate matches, the process waits; after wakeup, scanning restarts at the oldest retained message. Receive-clause bindings are transactional and local to the selected clause.

A receive may end with one `after duration => body` clause (D048-D051). The duration is an integer count of nanoseconds (0 through `NvMaxduration`) or `'infinity`. Any other value faults `bad_timeout`, and an out-of-range literal is a compile error. Duration literals such as `5s` are not implemented yet. The deadline is computed once, on entry. The timeout body runs only after a complete scan finds nothing, so a timeout is a lower bound on waiting and never fires while an acceptable message is queued. `after 0` is a single nonblocking scan.

D084: each scheduler checks its waiting processes' indexed deadlines before
every dispatch, including while other processes remain runnable. Expiry makes
a waiting process eligible on its owner's FIFO; it does not bypass the queue,
execute a timeout body directly, or take precedence over an acceptable
message. This is a scheduling-boundary guarantee, not a wall-clock latency
bound: a quantum, host I/O, collection, OS scheduling and the receiver's scan
may delay execution. Idle waits are bounded by the heap's earliest deadline.
A host runtime may narrow the duration ceiling with `NvLimits.maxduration`
(valid configuration: 1 through `NvMaxduration`); larger runtime durations
fault `bad_timeout`, including literals otherwise accepted by the compiler.
Zero and `'infinity` remain legal at every configured ceiling.

## Quoted strings

Double quotes enclose a binary literal in current source. Raw text contributes its source bytes, so UTF-8 text has the corresponding UTF-8 bytes. Supported escapes are `\n`, `\r`, `\t`, `\"`, `\\` and `\xHH` (two hexadecimal digits). Raw line breaks, raw NUL and unknown escapes are source errors. Strings compare and match exactly as binaries. Binary construction and pattern limits apply. Paths and argv retain their separate native NUL restriction. [D101](decisions.md)

## Binaries

A binary is an immutable, self-contained byte string (D076). It is never a view into another binary. Equality compares bytes exactly, and a binary prints as `<<b0, b1, ...>>`. The aggregate `<< segment, ... >>` has three segment forms:

- `v:W` with optional `/signed` or `/unsigned` and `/big` or `/little`: an integer segment. `W` must be a literal 8, 16, 32, or 64, and the default is unsigned big-endian (D078).
- `v:size/binary`: a sized binary segment, where `size` is a byte count.
- `v/binary`: an unsized binary segment.

`<<>>` is the empty binary. A segment value or size is one primary or unary expression, so parenthesize anything looser. The modifier names are ordinary identifiers outside modifier position.

Construction evaluates every segment value and size left to right, then builds the result (D077). It faults `badarith` on a non-integer integer value or size, and `overflow` on a value outside the segment's range. It faults `bad_binary` on a negative size or a non-binary `/binary` operand, and `system_limit` when the heap budget is exhausted (D079).

Matching proceeds left to right with no backtracking, and its bindings are transactional like every other pattern. Integer segments in a pattern are a variable, `_`, or an integer literal. A size may name a variable already bound outside the pattern or by an earlier segment of the same pattern. A size bound by the same or a later segment is a compile error. An unsized `/binary` segment is allowed only last in a pattern and binds the remaining bytes, possibly none. Without one, the pattern must consume the whole binary, so a trailing byte is a mismatch. A subject that is not a binary, is too short, or has a bad size is a mismatch, never a fault. A binding of a sub-binary copies its bytes. A sized wildcard such as `_:offset/binary` checks the same bounds and advances over those bytes without making a copy.

## Host output

`print(value)` and `eprint(value)` write a term to host stdout and stderr respectively, rendered exactly as `nvvalueprint` already renders it elsewhere (so an atom keeps its leading quote, e.g. `'hello_world`). Both are reserved intrinsics; the process forms are keywords instead (D058). Each blocks the calling process until the write completes and returns the atom `'ok` on success; a write failure faults the process with `io_error`. Both count as one ordinary reduction (D030) and never change process lifecycle state.

For formatted byte output to a device, the [fmt library](formatted-output.md) provides binary construction and device writes.

Ordering (D057 as restated by D086): output from one process appears in that process's program order. Output from different processes appears in dispatch order when both are dispatched by the same scheduler, and in no defined order across schedulers. A line -- the rendered value and its newline -- is never interleaved with another process's line, on any scheduler. With one scheduler (the default) every process shares that scheduler, so the guarantee is exactly D057's total dispatch order. There is no message or buffering guarantee beyond this. See D053 through D057 for the full rationale, including why this is not and will never be a general FFI.

## Local process monitors

`${pid, ref} = spawn_monitor worker(args...)` creates a child and registers its parent as watcher before the child can run. Even an immediate return, fault or explicit exit produces the corresponding outcome below. Arguments are evaluated left to right as for `spawn`. Failed creation or registration faults the parent and leaves no child running (D093).

`monitor(pid)` is a reserved one-argument intrinsic. It returns a fresh Ref. While the watcher lives, each successful call delivers one message of the form `${'down, ref, pid, kind, detail}`. Ordinary selective receive can match the bound ref and PID.

| Target outcome | Kind | Detail |
|---|---|---|
| Returned normally | `'normal` | `'none` |
| Faulted | `'fault` | Original fault atom |
| Explicit exit | `'exit` | Original exit term |
| Explicit exit whose payload could not be copied | `'exit_limited` | `'system_limit` |
| Already dead at registration | `'noproc` | `'none` |

Registering reserves ten mailbox words. The registration can fault with `mailbox_full` when its notification cannot fit, or `bad_pid` for a non-PID argument. A watcher that exits relinquishes its watches. A reused PID slot identifies a different target. See D092 for ordering and resource behavior.

`demonitor(ref)` cancels one of the calling process’s own pending watches. It returns `'true` on removal and immediately restores the ten reserved mailbox words. If target exit has already delivered the notice, it returns `'false` and leaves that notice available to receive. Unknown, foreign and previously cancelled Refs also return `'false`. A non-Ref faults `bad_argument`. The intrinsic applies to both forms of monitor creation (D094).

## Execution deadlines

`key = arm_deadline(ns)` sets one absolute execution deadline for the
calling actor and returns a fresh Ref (D109). The duration is a positive
integer number of nanoseconds up to the runtime duration limit. Invalid
durations fault with `bad_timeout`. Arming an already limited actor faults
with `bad_state`. Spawned processes have their own independent lifetimes.

`clear_deadline(key)` returns `'true` on removal and `'false` for a stale
or unrelated Ref. A non-Ref faults with `bad_argument`. The key can cross
a collection. A copy in another actor cannot disarm the original actor.

Time spent waiting, queued, running or collecting counts. A receive
may time out earlier. Matching a message, scanning past it or switching
to an infinite wait leaves the execution deadline intact. At or past
expiry, the next dispatch or attempt to clear the deadline faults with
`deadline_exceeded`. Monitors observe `'fault` and that atom. There is no
timeout message for a callback to consume. These operations are forbidden
in guards.

Execution continues to the next check. An actor can finish or perform
side effects within a quantum. Blocking host operations and GC can
delay enforcement. The [bounded pool](pool.md#worker-deadlines)
checks before publishing a successful callback result.

## Failure

Expected errors are ordinary values. A runtime fault terminates its process with an atom reason (D029, D091). A bytecode failure carrying a module atom preserves that exact atom. The reason survives the originating process and its heap. The CLI renders its bounded diagnostic as `fault <reason>`. Explicit `exit reason` carries an arbitrary term. Child faults remain isolated. A local monitor can observe the fault reason. Links and catch remain future language features.

Resource exhaustion must be detected and reported rather than causing memory corruption. Source expression nesting is limited to 256 and excessive nesting is an ordinary parse error. The runtime limits process count, mailbox and message words, non-tail call frames, term depth, and each process's heap words (`maxheap`: live heap, adopted fragments, and frame-stack capacity; D066). Exhausting call depth or the heap budget faults the offending process with `system_limit`. An over-depth or over-budget send reports `mailbox_full`. Equality and printing past the term-depth ceiling fault `system_limit` (D061). The portable provisional term-depth ceiling is 256, and a runtime may configure a smaller send ceiling.

## Machine boundary

Source semantics do not depend on pointer layout, host C structs, scheduler ownership, or Plan 9 file descriptors. Bytecode and terms must preserve that separation even when the first implementation uses convenient in-memory representations.

With `-I`, a scheduled entry receives the inherited stdin device PID before its ordinary arguments. Reads use Ref-correlated mailbox replies and can complete after a receive timeout. The request format, bounds, errors and lifetime are specified in [D095](decisions.md).

With `-O`, the stdout PID follows the optional stdin PID. A binary write returns the host byte count by message. A short count leaves the remaining suffix to the client. See [D096](decisions.md).

With `-D`, the entry receives a file-service PID after the optional stream PIDs. Opened handles are local PIDs owned by the opener. A timed-out receive leaves its operation pending. The file and TCP interfaces, capacity limits and close behavior are specified in [D097](decisions.md).

With `-P`, the entry receives the port-service PID after any stdin, stdout and file-service PIDs and before ordinary arguments. An actor calls `port.open_port(ports, path, args)` with a binary path and a tuple of binary arguments. On success it receives `${'ok, driver, ref}`. It can share the driver PID for packet calls. The opening actor receives one `${'port_exit, ref, status}` while it lives, even on immediate exit. The empty status binary indicates success. A nonempty binary carries the native failure text. See [D100](decisions.md#d100---actor-opened-drivers-and-exit-delivery).

With `-U fd` under `-r` or `-X`, the entry receives one shareable device PID for an inherited read/write descriptor. The peer follows any stdin, stdout, files and ports PIDs and precedes ordinary arguments, regardless of flag order. Reads and writes use the same message protocol and 1–4096 byte request bounds as the standard-stream devices. One request can be outstanding across both directions. Overlapping requests fault the sender with `io_busy`. `io.ioclose(peer)` retires the device; other holders of the underlying pipe endpoint can keep it open. The CLI displays the successful root result on stderr. [Run a duplex peer from rc](../examples/README.md#talking-to-one-peer-over-a-pipe)

For source modules, place `import name;` before the first function, mark public functions with `export fn`, and qualify external calls as `name.function(args)`. See [D098 and D099](decisions.md) for compile-time linking and framed port messages.

With `-P`, an actor may also request an event-enabled port. Its optional fd 3 carries independently framed events. One armed event read produces one correlated result. The source library supplies stable supervised service PIDs, bounded replacement and per-generation event credits. [Driver service contracts](../milestones/17-driver-services.md)

A supervised driver may use a per-dispatch receive deadline. On expiry its supervisor cancels the generation and sends a timeout error to the caller. Timing out an ordinary receive in the caller alone leaves the native operation outstanding. [D104](decisions.md#d104---optional-deadline-for-a-dispatched-driver-request)

## File-handle rewind

`io.iorewind(handle)` sends a correlated rewind request to an owned file handle. The native worker seeks to offset zero and replies with `'ok` or an I/O error. The file service checks ownership and serializes the request with other operations on the handle. M26 uses this operation between writing a connection-server query and reading its answer.
