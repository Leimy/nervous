# Nervous

The build queue runs Nervous regressions or an isolated 9front rebuild on an authenticated CPU server. [Using the queue](milestones/29-build-queue.md)

M28 demonstrates local one-for-one supervision with a remote observer. [Experiment and regression](milestones/28-local-supervision.md)

M27 adds atomic lookup and monitoring of a remote actor. A watch survives an individual channel failure and stays bound to the original actor across service replacement. [Process monitor API and regression](milestones/27-process-monitors.md)

Nervous is an experimental concurrent language and portable 64-bit virtual machine for 9front.

## Development handoff

Nervous actors can supervise a C driver, serve TCP clients, and divide a computation between arm64 and amd64 machines. The prime pool uses persistent TCP sessions and retries unfinished ranges after a worker exits. Actors can now look up a service on a named node and share one connection for messages and monitors. [Node sessions](milestones/25-node-sessions.md) · [Starting and using the mapper](milestones/26-node-mapper.md) [Distributed messaging](milestones/24-distributed-messaging.md) [TCP service example](examples/tcp_driver.nv) · [Worker-pool results](milestones/23-configurable-pool.md#verification)

## How to read this repository

Minimum context for making progress, in order:

1. `README.md` (this file).
2. `STATUS.md`: milestone ledger and historical checkpoint records.
3. `docs/CURRENT-STATE.md`: accepted runtime baseline and next steps.
4. `docs/README.md`: documentation structure and quick start guide.
5. `docs/architecture.md`: how the components fit together (overview, not normative).
6. `docs/semantics.md`: the normative language contract.
7. `docs/bytecode.md`: instruction set and verification rules.
8. `docs/decisions.md`: settled design decisions D001–D104.

`docs/README.md` indexes every file in `docs/`. The design-rationale files (`docs/language-semantics.md`, `runtime.md`, `distribution.md`, `language-philosophy.md`, `future-work.md`) explain why the language is shaped as it is. They are split from the deprecated `nervous_design.md` and still use superseded syntax, so read them for motivation, not for rules.

Read `COORDINATION.md` only when more than one agent is working. Do not read `docs/review-findings-archive.md`, `docs/review-05.md`, or `nervous_design.md` for forward work; they are historical records, kept for audit and for the rare regression investigation into closed work. `docs/review-findings.md` is short and worth a glance only if a review gate is open.

Full map:

- `README.md`: project map and milestone order.
- `COORDINATION.md`: multi-agent roles, ownership, handoff, and integration protocol.
- `STATUS.md`: active coordinator, task assignments, write ownership, and milestone state.
- `docs/README.md`: index of `docs/`, marking which files are normative.
- `docs/architecture.md`: component overview with pointers to source and decisions (not normative).
- `docs/semantics.md`: compact normative language contract.
- `docs/decisions.md`: compact decision records (D001–D104).
- `docs/language-semantics.md`, `docs/runtime.md`, `docs/distribution.md`, `docs/language-philosophy.md`, `docs/future-work.md`: design rationale split from `nervous_design.md`. They are not normative and still use superseded syntax; see each file's header note.
- `docs/questions.md`: unresolved semantic questions by owning milestone.
- `docs/format.md`: canonical formatting contract and current limitations.
- `docs/bytecode.md`: instruction set, verification, and VM semantics.
- `docs/review-findings.md`: persistent adversarial-review findings, severity, ownership, and disposition, for gates still open to new entries.
- `docs/review-findings-archive.md`: findings from permanently closed gates (R1 and R2), relocated out of `review-findings.md` to keep it short. Read only when investigating a regression in already-closed work.
- `docs/review-05.md`: completed milestone 05 adversarial-review record, code/evidence map, and scope boundaries.
- `milestones/`: one bounded implementation context per file.
- `nervous_design.md`: **deprecated** — historical reference only; read the files above for normative specifications.

Implementation source lives under `cmd/`, `lib/`, and `include/`. Tests and examples live under `tests/` and `examples/`.

## Milestone order

1. `milestones/00-bootstrap.md` - repository skeleton and build conventions.
2. `milestones/01-frontend.md` - lexer, parser, AST, and AST printer.
3. `milestones/02-bytecode.md` - symbolic bytecode, verifier, and disassembler.
4. `milestones/03-interpreter.md` - one-process register VM.
5. `milestones/04-patterns.md` - transactional exact matching and clauses.
6. `milestones/R1-foundation-review.md` - consolidate execution, compiler ownership, regressions, and documentation before process integration expands.
7. `milestones/05-processes.md` - cooperative processes, copied messages, and selective receive.
8. `milestones/06-timeouts.md` - timers and receive deadlines.
9. `milestones/R2-concurrency-review.md` - adversarial process, mailbox, timer, fairness, and lifecycle review.
10. `milestones/07-io.md` - basic host output (`print`/`eprint`) through the existing host-callback boundary; no general FFI.
11. `milestones/08-memory.md` - process-local heap and garbage collection.
12. `milestones/09-binaries.md` - initial binary construction and matching.
13. `milestones/R3-memory-review.md` - adversarial GC, roots, fragments, representation, and binary ownership review.
14. `milestones/10-multicore.md` - `rfork` schedulers and work movement.
15. `milestones/R4-multicore-review.md` - mandatory ownership, wakeup, migration, and shutdown review within multicore acceptance.
16. `milestones/11-fault-reasons.md` - first-class runtime fault atoms and their lifetime across process exit.
17. `milestones/12-local-monitors.md` - one-shot death notifications, bounded delivery and watcher lifetime.
18. `milestones/13-atomic-spawn-monitor.md` - atomic child creation and registration for its actual exit outcome.
19. `milestones/14-monitor-cancellation.md` - cancel a pending monitor and reclaim its mailbox reservation.
20. `milestones/15-message-io.md` - message-based host I/O, inherited streams, opened files and TCP on 9front.
21. `milestones/16-modules.md` - source modules, static linking, and external port drivers.
22. `milestones/17-driver-services.md` - quoted binary strings, driver supervision and unsolicited events.
23. `milestones/18-supervised-tcp.md` - socket ownership, multi-client recovery and shutdown.
24. `milestones/19-driver-deadlines.md` - recovery after a dispatched driver request times out.
25. `milestones/20-frame-deadlines.md` - reclaiming handlers occupied by incomplete TCP frames.
26. `milestones/21-worker-pool.md` - distributing prime counts over TCP and recovering unfinished chunks.
27. `milestones/22-persistent-connections.md` - one connection per worker and recovery during reuse.
28. `milestones/23-configurable-pool.md` - configurable endpoints and recovery from multiple worker losses.
29. `milestones/24-distributed-messaging.md` - explicit remote messaging and monitors.
30. `milestones/25-node-sessions.md` - shared connections and registered actors.
31. `milestones/26-node-mapper.md` - host-local registration and named discovery.

Transparent forwarding of PID values, maps, floats, links, general FFI, code replacement, and static analysis are intentionally outside this sequence. D053 explains why basic I/O does not need general FFI and is in scope as its own milestone instead.

## Current position

Milestones 00–22 and reviews R1–R4 are complete on 9front/arm64. Actors can watch a child's outcome, use inherited streams, open files and TCP connections, and launch external drivers. Source modules compile into self-contained bytecode. The M23 full checkpoint stopped in the M20 supervised TCP whole-frame expiry test. [Guest results](bench/runs/m23-configurable-pool/summary.txt)

## Try it

For the project build, regression and benchmark checkpoint, run
`rc /usr/dave/work/nervous/tests/checkpoint.rc`. It builds the working tree,
runs all three regression modes and the checkpoint benchmarks, and saves
labeled logs in a new results directory. See `tests/README.md` for scope and
remaining manual checks.

To read stdin by message on 9front, run `echo abc | ./nervous -I -r tests/io/read.nv main`. The CLI passes a device PID as the first argument. This program requests four bytes and returns `${'ok, <<97, 98, 99, 10>>}`. Saved bytecode accepts the same option with `-X`. For raw output, `./nervous -O -r tests/io/stdout.nv writeonly >payload` writes bytes 0, 255 and 65 to the file and reports `${'ok, 3}` on stderr. With both flags the entry arguments begin with stdin, then stdout.

With `-D`, the entry function receives a file-service PID after any stdin and stdout PIDs. Use `import io;` and qualified calls such as `io.ioread(dev, 4096)`. Use `import tcp;` for TCP connections. Compile with `-L lib` from the project root. Applications built by concatenating library files should switch to imports and qualify their library calls. The [M15 record](milestones/15-message-io.md) includes the protocol and guest regression commands.

Build the command and test programs with `mk tests` (object files and binaries are ignored by git; `mk clean` removes them). Format a source example with `./nervous -f examples/arithmetic.nv`, compile it to verified symbolic bytecode with `./nervous -c examples/arithmetic.nv`, or execute it with `./nervous -r examples/arithmetic.nv main`. `-c`'s output is a module in the "Symbolic Bytecode v0" text format (`docs/bytecode.md`) and can be saved to a file; `./nervous -X saved.nvbc main ...` loads and verifies that file and runs it under the same process scheduler as `-r`, letting a compile step be timed once and separately from any number of subsequent runs. `-b` verifies and disassembles a saved bytecode file. `-x` and `-t` run it through the standalone single-process executor with no host callback table installed, so a program that spawns, sends, receives or does I/O (anything using processes, like the ring/waiters/sieve examples below) faults `bad_process_context` under `-x`/`-t` and must use `-X` instead. The process example `examples/pingpong.nv` demonstrates `self`, `spawn`, `!` (copied send), selective receive, and `exit` at source level; run it through the cooperative scheduler with `./nervous -r examples/pingpong.nv main`. `./nervous -r examples/rpc.nv main` adds Ref-correlated request/reply and preservation of an earlier unmatched response. `./nervous -r examples/hello.nv main` demonstrates milestone 07's host output: it prints `'hello_world` during execution, then `'ok` as the final root value. `examples/sieve.nv` uses `if`, processes-as-data, and tail-recursive message loops; calls in tail position replace their frame (D047, `docs/semantics.md`), which is what lets a receive loop run indefinitely under the frame limit. `examples/ring.nv` (message passing around a ring), `examples/isolation.nv` (a child faults; siblings and root continue, and `after` detects the lost reply), and `examples/ioserver.nv` (I/O as a Ref-correlated message exchange with a device process) each demonstrate one runtime goal; see `examples/README.md`.

`nervous -s -r file main` adds scheduler statistics on stderr after the run (wall time, processes, dispatches, reductions, messages and nanoseconds per message, host allocation high-water mark, and per-process live heap samples after GC); `bench/run.rc` uses it to time the ring, idle-waiter, and sieve shapes, and `bench/README.md` records the baseline numbers.

Source written in the previous syntax (`fn name { ${..} => body; }`, `send(...)`, `spawn(...)`) is converted with `./nervous -F old.nv > new.nv`; see D058 in `docs/decisions.md`.

## Inline garbage collection

Execution now collects automatically at instruction boundaries. `-H words` sets the per-process budget for used heap objects, adopted fragments and retained frame-stack capacity; 0 (the default) is unlimited. `-G` forces a collection at every allocating-instruction reservation. Both apply to `-r`, `-X`, `-x` and `-t`; collection itself consumes no reductions. For example:

```rc
./nervous -s -H 4096 -r examples/ring.nv main
./nervous -G -r examples/rpc.nv main
rc tests/run.rc
nervous_gcstress=1 rc tests/run.rc
nervous_gcstress=1 nervous_gcoffload=1 rc tests/run.rc
```

The three `run.rc` lines are the regression bar (R3, `milestones/R3-memory-review.md`): normal execution, every reservation collecting inline, and every real collection running in a forked collector proc. All three must pass before a change is accepted.

Missing, empty or `0` means normal execution; `1` enables stress, and `-G` also enables it. Other nonempty environment values produce a diagnostic naming `nervous_gcstress`. The repaired runners use `rfork e` to preserve the inherited setting in a private environment. The environment setting makes CLI invocations in the suite use stress mode; C fixtures retain their explicit settings, and the automatic-memory fixture runs both normal and stress configurations. `rc tests/memory/run.rc` isolates collector and reservation/retry tests. This inline checkpoint is accepted (D072); off-process collection (D074) is also implemented, accepted (M08-T04c), and policy-tuned (M08-T04d, D075).

`-o words` (D074) sets the off-process collection threshold: a heap with at least `words` used-plus-adopted words collects in a separate forked proc instead of inline, so one large collection pauses only its own process. `0` (the default) never offloads; `1` forces every real collection off-process. Only `-r`/`-X` build a scheduler, so unlike `-H`/`-G` this has no effect under `-x`/`-t`. `$nervous_gcoffload` supplies the default the same way `$nervous_gcstress` does for `-G`. The default stays `0`: M08-T04d measured a real crossover (off-process hurts at a 50000-word live set, helps at 500000) but only bracketed it, not located it, so no positive default is supported by the evidence (D075, `bench/README.md`). Native fixtures select their own limits, including forced offload in the collector lifecycle tests.

## Multicore

`-p N` (D081-D089; 1 through 64, default 1) runs the scheduler on N Plan 9 procs created with `rfork(RFPROC|RFMEM)`. They share the process table, run queues, mailboxes and atom table; a message between processes on different schedulers is the same single copy into a malloc'd fragment it always was, appended under the machine gate plus all owner shards, and the receiver reads it in place. Each process is owned by one scheduler at a time: a new process starts on its spawner's scheduler, a wake goes to the owner's queue, and an idle scheduler steals from another's backlog. Language semantics do not change with N (`docs/semantics.md`, "Processes and messages"); the one visible difference is that output lines from processes on different schedulers have no defined relative order (D086). `-p` applies to `-r`/`-X` only, like `-o` and `-w`. With `-s`, one `stats: sched N:` row per scheduler follows the totals, with the D088 counters: dispatches, own and remote enqueues, steals taken and given, wakes sent and received, sleeps and sleep time, deadline fires, lock acquisitions and wait time. For example:

```rc
./nervous -s -p 4 -r examples/sieve.nv main 5000
./nervous -s -p 2 -r examples/ring.nv main 1000 2000
./nervous -s -p 4 -r bench/cpubound.nv main
```

N=1 skips runtime locking by default. Matched pre/post T02 runs did not
reproduce the earlier broad single-scheduler slowdown.
At N>1, local scheduling/receive/GC use owner shards; send/ref/steal/idle still
use the machine gate plus all shards (`docs/sharding.md`). CPU/GC scales in
the retained first slice; message-bound workloads still do not. Validate future
runtime changes with the one-command checkpoint above and review its timing
flags separately from correctness.

`-w visits` (D080) caps the node visits one traversing instruction (`==`, `print`/`eprint`, the root `return`/`exit` copy, `spawn`'s argument copy) may make; a traversal beyond it faults that process with `system_limit`, the same way the depth ceiling does. `0` (the default) is no cap. Independently of the cap, those instructions always charge one reduction per 8 visits, so `nervous -s` reduction totals for programs heavy in `==` are slightly higher than before D080. Like `-o`, this applies to `-r`/`-X` only.

## Working with multiple agents

Before assigning work, claim the coordinator role in `STATUS.md` and follow `COORDINATION.md`. Every task must have a bounded objective, dependencies, acceptance checks, and an exclusive canonical write set. Workers do not edit shared status, decision, header, or build files unless those paths are explicitly assigned.

Milestones and mandatory review gates are integrated in order. A review gate may pause an active capability milestone when accumulated risk is recognized. Parallel work is permitted only for disjoint files behind settled interfaces; one coordinator reviews and builds all handed-off work before acceptance.

## Document rule

Keep each milestone self-contained and small. Record a new cross-cutting semantic decision in `docs/decisions.md`; record implementation details only in the milestone that owns them. Do not grow this README into a second design document.
