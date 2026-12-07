# Resume work on Nervous

The checkout on limb (9front/arm64) is `/usr/dave/work/nervous`. M32 is the latest accepted numbered milestone. [Milestone and task ledger](STATUS.md)

## Last acceptance

- **M32, limb and zombie.** Each host verified a 10,000-element list sent to another local actor with forced collection. The regression covers order, scheduler progress, nesting and work limits. [M32 record and focused command](milestones/32-lists.md)

- **Day 4, limb (arm64).** The puzzle suite passed. Perilous Pier returned 16 for each published sample from source and saved bytecode. A four-line fixture returned 4 for independent lines and 2 for the joined barcode. [Example and commands](examples/README.md#2026-day-4--perilous-pier) · [Puzzle driver](tests/puzzles/run.rc)
- **M31, limb (arm64) and zombie (amd64).** Both native suites passed for the grid change and Foggy Forest. Both hosts ran the same traversal with flat and row-map storage. [Acceptance and benchmark evidence](milestones/31-grid-collections.md)

## Reproduce on limb

From the checkout, run the relevant commands in rc. The puzzle driver takes an absolute project root and creates a fresh results directory. Remove that directory after success, or keep it to inspect a failure.

```rc
cd /usr/dave/work/nervous
mk nervous && rc tests/puzzles/run.rc /usr/dave/work/nervous /tmp/nervous-puzzles-$pid && rm -r /tmp/nervous-puzzles-$pid
```

For the full ordinary suite run `mk tests && rc tests/run.rc`. For a runtime change, `rc tests/checkpoint.rc` builds the tree, runs the ordinary, forced inline-GC and forced offload-GC suites, and saves benchmark logs. Zombie queue jobs run the submitted revision. [Test guide](tests/README.md) · [Queue and worker setup](milestones/29-build-queue.md)

## Open work

M33 has established a pinned hybrid SSH node session between limb and zombie. The two-host regression now verifies receiver and backend exit on amd64 after a normal disconnect and a TCP hangup. One client actor now reconnects and looks up both counters again after receiving both proxy-down messages. Client-key rollover is covered from enrollment through retirement. Limb also rotates the server host pin across a same-VM reconnect and rejects the retired host before user authentication. Zombie can now keep a native SSH listener on one address across connections. See the [deployment command](man/1/nvssh-accept). Direct TCP distribution still assumes trusted peers. Forwarding arbitrary PIDs, idle admission, and sender assistance remain open. [M33 measurements and reproduction](milestones/33-authenticated-streams.md) · [Tasks](STATUS.md#task-ledger) · [Performance work](bench/README.md#current-performance-work)
