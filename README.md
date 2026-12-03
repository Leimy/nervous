# Nervous

Nervous is a concurrent language and portable 64-bit VM for 9front. Start `./nervous -i` to load a module, spawn an actor, and exchange messages across prompts. The language supports checked integers and finite binary64 floats. Try `5 / 2.0` for a float result. [REPL transcript](milestones/30-repl.md) · [Numeric semantics](docs/semantics.md#floating-point)

Actors can supervise C drivers, serve TCP clients and exchange messages with registered actors on other nodes. The build queue uses these capabilities to dispatch jobs to a second 9front host. [Distribution](docs/distribution.md) · [Build queue](milestones/29-build-queue.md)

The default VM resumes fast integer and branch execution across register calls and returns. Its scheduling and GC regressions run with the ordinary test suite. [Executor semantics](docs/bytecode.md) · [Regression coverage](tests/README.md#frame-re-entry)

## How to read this repository

Minimum context for making progress, in order:

1. `README.md` (this file).
2. `STATUS.md`: milestone ledger and historical checkpoint records.
3. `docs/CURRENT-STATE.md`: accepted runtime baseline and next steps.
4. `docs/README.md`: documentation structure and quick start guide.
5. `docs/architecture.md`: how the components fit together (overview, not normative).
6. `docs/semantics.md`: the normative language contract.
7. `docs/bytecode.md`: instruction set and verification rules.
8. `docs/decisions.md`: settled design decisions through D105.

`docs/README.md` indexes every file in `docs/`. The design-rationale files (`docs/language-semantics.md`, `runtime.md`, `distribution.md`, `language-philosophy.md`, `future-work.md`) explain why the language is shaped as it is. They are split from the deprecated `nervous_design.md` and still use superseded syntax, so read them for motivation, not for rules.

Read `COORDINATION.md` only when more than one agent is working. Do not read `docs/review-findings-archive.md`, `docs/review-05.md`, or `nervous_design.md` for forward work; they are historical records, kept for audit and for the rare regression investigation into closed work. `docs/review-findings.md` is short and worth a glance only if a review gate is open.

Full map:

- `README.md`: project map and milestone order.
- `COORDINATION.md`: multi-agent roles, ownership, handoff, and integration protocol.
- `STATUS.md`: active coordinator, task assignments, write ownership, and milestone state.
- `docs/README.md`: index of `docs/`, marking which files are normative.
- `docs/architecture.md`: component overview with pointers to source and decisions (not normative).
- `docs/semantics.md`: compact normative language contract.
- `docs/decisions.md`: compact decision records.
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

32. `milestones/27-process-monitors.md` - atomically resolve and watch a remote actor.
33. `milestones/28-local-supervision.md` - local one-for-one supervision with a remote observer.
34. `milestones/29-build-queue.md` - queue builds and rebuild 9front in an isolated worker root.
35. `milestones/30-repl.md` - keep actors, bindings and a mailbox across interactive prompts.

Transparent forwarding of PID values, general-purpose built-in maps, links, general FFI, code replacement, and static analysis are intentionally outside this sequence. D053 explains why basic I/O does not need general FFI and is in scope as its own milestone instead.

## Current position

M31 is the latest numbered milestone. It adds Foggy Forest and flat grid reads for search workloads. [M31 acceptance](milestones/31-grid-collections.md) Earlier work added finite floats and improved call dispatch and actor sends. A parked scheduler now receives actor deadline wakes on its ordinary work semaphore. The milestone ledger records acceptance, and the benchmark guide points to the measurements and outstanding performance questions. [Ledger](STATUS.md#milestone-ledger) · [Performance](bench/README.md#current-performance-work)

Use the [formatted output module](docs/formatted-output.md) to build a binary or write a formatted record to a device.

For puzzle programs, see [collections and integer maps](docs/collections.md) and the [runnable puzzle examples](examples/README.md#puzzle-input-and-collections).

## Try it

For the project build, regression and benchmark checkpoint, run
`rc /usr/dave/work/nervous/tests/checkpoint.rc`. It builds the working tree,
runs all three regression modes and the checkpoint benchmarks, and saves
labeled logs in a new results directory. See `tests/README.md` for scope and
remaining manual checks.

### Standard input and output

The shell connects stdin and stdout with pipes or file redirection. For source runs (`-r`) and saved bytecode runs (`-X`), `-I` and `-O` give the entry actor device PIDs for those streams. Both flags stand alone. To pass one read/write descriptor, use `-U` followed by its number. With no other services or arguments, the launcher calls the entry as shown below.

| Flags | Entry called | Where the CLI prints the returned value |
|---|---|---|
| None | `main()` | stdout |
| `-I` | `main(input)` | stdout |
| `-O` | `main(output)` | stderr |
| `-I -O` | `main(input, output)` | stderr |
| `-U fd` | `main(peer)` | stderr |

The caller chooses the devices. Actors can pass their PIDs to workers. For example, this rc command lets Dusty Shed read from a file and write just the two labeled answers to another:

```rc
./nervous -I -O -L lib -r examples/dusty_shed.nv main <day1.in >answers.txt
```

Here `<day1.in` supplies stdin and `>answers.txt` captures stdout. Dusty Shed writes the answer bytes with `fmt.write(output, ...)` and returns `'ok`, which the CLI displays on stderr. The built-ins `print(value)` and `eprint(value)` display a term directly on host stdout and stderr without a device argument. An explicit `print` in this example would also go into `answers.txt`. [Formatted output](docs/formatted-output.md)

### Talking to one peer over a pipe

Use `-U fd` to give an actor one device PID for both directions of an inherited read/write descriptor. In rc, this command connects descriptor 3 on each side to opposite ends of one pipe:

```rc
@{echo ping >[1=3]; read <[0=3]} |[3=3] ./nervous -U 3 -L lib -r examples/pipe_peer.nv main
```

The left side writes `ping` and reads `pong` back on fd 3. The peer example reads one line with `lines.readline`, closes the reader, then writes `pong` with `io.iowriteall` on the same duplex device. The request can arrive over several writes. The left side displays the reply on stdout. Nervous reports its return value `'ok` on stderr. Use `-I -O` for a filter that reads from one stream and writes to another. [Pipe peer source](examples/pipe_peer.nv)

### Publishing a peer in /srv

`srv -e` runs its first argument as an rc command. It creates one pipe, connects the command's fd 0 and fd 1 to the same end, and posts the other end under the supplied service name. Nervous uses `-U 0` to read and write through fd 0. Keep diagnostics on stderr because anything written to stdout also reaches the client.

Run this from the project root on 9front. The outer block holds a lease on a fresh service directory. The inner shell binds it over its own `/srv`, so the example can always use the name `nervous-ping`.

```rc
<[4]/srv/clone {
    board=`{read <[0=4]}
    <[4=]@{
        rfork n || exit namespace
        bind -c /srv/$board /srv || exit bind
        srv -e 'exec ./nervous -U 0 -L lib -r examples/pipe_peer.nv main' nervous-ping || exit post
        <>[3]/srv/nervous-ping {
            echo ping >[1=3]
            read <[0=3]
        }
    }
}
```

The client opens the name once for reading and writing and receives `pong`. The actor's return value `'ok` goes to stderr. When the outer block ends, fd 4 closes and 9front drops the posting. Other opens of the same name share the posted endpoint, so independent clients could consume one another's replies. Mounting a service requires a peer that speaks 9P. [Regression](tests/io/srv-peer.rc) · [srv(3)](https://man.aiju.de/3/srv) · [srv(4)](https://man.aiju.de/4/srv)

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

`-p N` (D081-D089; 1 through 64, default 1) runs the scheduler on N Plan 9 procs created with `rfork(RFPROC|RFMEM)`. They share the process table, run queues, mailboxes and atom table; a message between processes on different schedulers is the same single copy into a malloc'd fragment it always was, appended under the verified recipient’s shard on the ordinary actor path, and the receiver reads it in place. Each process is owned by one scheduler at a time: a new process starts on its spawner's scheduler, a wake goes to the owner's queue, and an idle scheduler steals from another's backlog. Language semantics do not change with N (`docs/semantics.md`, "Processes and messages"); the one visible difference is that output lines from processes on different schedulers have no defined relative order (D086). `-p` applies to `-r`/`-X` only, like `-o` and `-w`. With `-s`, one `stats: sched N:` row per scheduler follows the totals, with the D088 counters: dispatches, own and remote enqueues, steals taken and given, wakes sent and received, sleeps and sleep time, deadline fires, lock acquisitions and wait time. For example:

```rc
./nervous -s -p 4 -r examples/sieve.nv main 5000
./nervous -s -p 2 -r examples/ring.nv main 1000 2000
./nervous -s -p 4 -r bench/cpubound.nv main
```

N=1 skips runtime locking by default. Matched pre/post T02 runs did not
reproduce the earlier broad single-scheduler slowdown.
At N>1, local dispatch, receive and GC use the owner shard. Ordinary sends recheck the PID generation and owner under the recipient shard. Devices and failed rechecks take the structural path. Stealing and idle publication still take the gate and all shards. [Protection map](docs/sharding.md) · [Four-scheduler results](bench/runs/remote-send/README.md)

`-w visits` (D080) caps the node visits one traversing instruction (`==`, `print`/`eprint`, the root `return`/`exit` copy, `spawn`'s argument copy) may make; a traversal beyond it faults that process with `system_limit`, the same way the depth ceiling does. `0` (the default) is no cap. Independently of the cap, those instructions always charge one reduction per 8 visits, so `nervous -s` reduction totals for programs heavy in `==` are slightly higher than before D080. Like `-o`, this applies to `-r`/`-X` only.

## Working with multiple agents

Before assigning work, claim the coordinator role in `STATUS.md` and follow `COORDINATION.md`. Every task must have a bounded objective, dependencies, acceptance checks, and an exclusive canonical write set. Workers do not edit shared status, decision, header, or build files unless those paths are explicitly assigned.

Milestones and mandatory review gates are integrated in order. A review gate may pause an active capability milestone when accumulated risk is recognized. Parallel work is permitted only for disjoint files behind settled interfaces; one coordinator reviews and builds all handed-off work before acceptance.

## Document rule

Keep each milestone self-contained and small. Record a new cross-cutting semantic decision in `docs/decisions.md`; record implementation details only in the milestone that owns them. Do not grow this README into a second design document.
