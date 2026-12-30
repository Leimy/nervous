# M47. Four schedulers waiting in qlock on limb

The original control stopped completing work. The available stacks do
not establish a lock-order cycle. The stock scheduler and the original
executable both completed repeated runs. Leave the cause open.

## Optional progress watchdog

Run these from the Nervous root on a segflush-fixed ARM64 9front guest.
The first command checks the watchdog itself. The other two enable it
for the four-scheduler, JIT-enabled ownership stress workloads.

```rc
rc bench/runs/m47-qlock/capture.rc check
rc bench/runs/m47-qlock/capture.rc -w 500 smoke
rc bench/runs/m47-qlock/capture.rc -w 3000 full
```

The argument to -w is the maximum observed interval without reduction
progress in milliseconds (200 through 60000). Smoke runs 100 waves per
workload. Full runs the watched groups w1 through w3 below. The original
smoke and full modes without -w still include the uninstrumented controls.
Use those for the original comparisons. The watchdog adds overhead and
runs only in the private stress build.

The gate and four shard owner words now sit 128 bytes apart. On
Apple ARM64, packing those atomics together made unrelated schedulers
contend on the same cache line. Keep the stride in [capture.acid](capture.acid)
in sync with [watch.h](watch.h). Use the matching script for older
executables. The historical runs below used packed owners.

[guard.c](guard.c) starts the driver in a fresh note group and monitors
it from a separate process. Each scheduler publishes its PID and cumulative
reductions in a small shared segment. The monitor reads these counters
without acquiring a runtime lock. It uses monotonic uptime, resets its
deadline on any progress and confirms a suspected stall across one more
poll (at most 50 ms between requested samples). The clock covers startup
and shutdown too. Choose an interval longer than the expected gaps between
completed turns. This is a whole-workload check. A busy peer can mask
one stranded actor. A long legitimate pause can still exceed the limit.

On a confirmed timeout, the monitor asks Acid for two live snapshots
separated by at least 150 ms, stops only the workload note group, waits
for the root and checks that registered schedulers have disappeared.
The stress run fails and leaves the private directory printed at startup.
Look at `active` for the group and trial, `current/progress` for the
counters, and `current/before` and `current/after` for ownership, queue
tags, per-PID status and stacks. A `done` file marks a complete pass.
The snapshots are sequential and best effort. The helper has an eight
second limit per pass. The linked qlguard and generated sources remain
in the failed workspace. The watchdog does not restart a stalled job.

The check command deliberately holds shard zero while scheduler 2 waits
for it with the gate held. Schedulers 1 and 3 queue on the gate. The
test matches each waiter's tag and lock address against the stacks,
checks the same chain in both snapshots, and requires all four PIDs to
be gone. Then it paces real actor turns and checks that a fold wave can
take longer than the threshold without an alarm. It retains those test
captures under `stall/` and the slow results under `slow/` within the
printed directory. It never forces a stall during a normal stress run.

For a successful guarded full run, fetch its private directory with
vzget-tree.sh and run `python3 /path/to/m47-qlock/report.py --watched /path/to/results/logs`
in a new host directory. This verifies the driver's answers and accounting
and matches every monitor total against the driver. It writes watchdog.tsv.
Remove only the printed scratch directory after saving the results.

### Watchdog results on limb

With a 500 ms limit the forced stall was confirmed at 560 ms. Both
passes showed scheduler 0 holding shard 0, scheduler 2 holding the
gate and waiting for that shard, and schedulers 1 and 3 waiting for
the gate. The monitor joined the root and verified all four PIDs had
exited. The paced control finished in 1,942 ms with 38 progress samples
and no capture. Each of its three waves exceeded 500 ms.

The [guarded matrix](watchdog.tsv) used the same limit. All 171 runs
lasted longer than 500 ms and finished without an alarm. All 17,100
waves returned the expected answers and the final reduction totals
matched in every run. The forced chain tests the diagnostic. The
original stall has yet to recur.

## Original evidence

The spawn placement experiment stalled in
block 8 of the extra three-way comparison. The saved command was
`./cwall many.nvb folds 4 100 0`. The final zero disables placement.
Multicore JIT was enabled. The driver prints timings after joining the
workers, so an empty output file cannot identify the last finished wave.

All four workers were sampled in rendezvous via qlock. Locations below
use the original compare.c and the corresponding [stock scheduler](../../../lib/sched.c).
The stacks were read one after another. The status files show process
ages around 49 seconds, which do not measure time spent in a given wait.

| Scheduler | PID | Lock requested | Call path | compare.c / stock line |
|---|---:|---|---|---|
| 0 | 1300990 | shard 0 | step after actor execution, reacquiring local protection | 2177 / 2112 |
| 1 | 1300991 | gate | step after releasing local protection for terminal handling | 2222 / 2157 |
| 2 | 1300992 | shard 0 | idle entry via lockrt | 2521 / 2455 |
| 3 | 1300993 | shard 0 | idle return via lockrt after semacquire | 2579 / 2513 |

The linked code confirms two qlock sites in lockrt. The gate call is at
+0x38 and the shard call at +0x70. Acid shows +0x34 and +0x6c in the
caller frames. The gate is 0x93d90 + 0x2f0 = 0x94080. The first shard
starts at 0x95170. A layout check compiled with 7c confirmed QLock is
32 bytes. The saved reads at offsets 0, 8 and 16 cover the internal
spin lock, locked flag and head. They gave 0, 1, 0x60bf8 for the gate
and 0, 1, 0x60c28 for shard 0. Neither contains the owner's PID.

A local operation holds one shard. A global operation takes the gate,
then shards in ascending order, and releases in reverse. Worker 1
dropped its shard before calling lockrt. Worker 0 was returning from
unlocked execution. Neither stack shows a holder of shard 0 waiting for
the gate. Workers 2 and 3 each appear past gate acquisition and waiting
for the first shard. Under ordinary exclusion, at most one can be in
that position at once. Assigning either one ownership from the old dump
would be speculation. The queue tails, next pointers, waiter tags,
handoff history and a second set of stacks are missing. The old record
cannot distinguish inconsistent observations, an outstanding handoff,
a lost release or a mutual-exclusion failure.

## Reproduction attempts

All measured runs used the original verified image, four schedulers on
limb, both JITs and multicore JIT enabled, forced GC and GC offload
disabled. Each process ran 100 waves of 16 workers. Some groups ran
concurrently to exercise contention. These are progress checks only.
The original failure is separate from the completed runs below.

| Executable | Fold runs | Local service runs | Hashmap runs | Stalls |
|---|---:|---:|---:|---:|
| Stock M47 scheduler and measure driver | 300 | 160 | 90 | 0 |
| Exact archived control, placement off | 100 | 0 | 0 | 0 |
| Stock policy with ownership probes | 80 | 56 | 35 | 0 |

The [verification table](checks.tsv) covers all 82,100 waves. Checks
include answers, worker JIT totals, sends and reductions adjusted for
three instructions per empty receive. The stock groups are s1 through
s4, the recorded control is r1 and the watched groups are w1 through
w3. The stock binary uses the unmodified working M47 sources on limb.
The private build produced byte-identical many.nvb and stock measure
images on a second build.

The [watch build](watch.h) checks ordering, ownership before release,
exclusive acquisition and empty queues after join. It records the
rendezvous tag and checks the exchanged values for the installed libc
QLock implementation. Across 171 runs it counted 661,371,776 successful
acquisitions including 3,516,235 gates, 6,592,251 paired handoffs and
zero interrupted exchanges. All checks passed. The extra atomic
operations and instrumentation affect timing. Owner records cover
the interval between qlock returning and the start of qunlock. During
handoff the locked flag may legitimately be set with no recorded owner.

A [separate C exercise](gates.c) used four processes, one gate and four
shards, both mixed local/global and all-global traffic. With default
placement both 600,000-turn tests finished. Pinning the four children
to separate virtual CPUs made a long run extremely slow. Successive
turn counts were advancing even when all workers appeared in Rendez.
That run was stopped and both 3,200-turn pinned checks completed. The
busy field counts attempts that saw an active owner before qlock. It
excludes the handoff interval. No CPU settings persist after exit.

## Repeat and capture

On limb, from the project root, run `rc bench/runs/m47-qlock/capture.rc smoke`
for a short check or replace smoke with full. Full accepts the old
control directory as an optional second argument. The original is at
`/tmp/nervous/spawn-1F5QvfXy/failure/stall` on limb. Use only your own
saved build. The wrapper checks image identity. It builds under a new
private directory, prints its path and removes successful build products.
For a full run fetch the results with vzget-tree.sh. Run
`python3 /path/to/m47-qlock/report.py /path/to/results/logs` in an
empty output directory. Remove only the printed scratch directory once
the logs are verified.

The [positive control](check.rc) holds shard 0 for 2.5 seconds before
dispatch. Worker 2 acquires the gate and waits on that shard. Workers
1 and 3 queue on the gate. The [Acid script](capture.acid) showed that
chain including all three queue tags. The fold completed correctly
when the hold expired. Only qlcheck injects this delay.

If active stops changing in a watched run, confirm the process belongs
to the current benchmark. From the scratch bin directory, use
`acid PID qlwatch <capture.acid` with the numeric PID. Repeat after
several seconds and save both outputs. For each worker also save the
output of `echo 'stk()' | acid PID qlwatch` and its /proc/PID/status.
The owner table is in qlwatch, qlcheck and qlguard. For stock, save stacks
using qlstock and inspect the QLock queues at the addresses they show.

In the ARM64 probe, lane IDs are zero-based. Owner zero means no active
holder, otherwise subtract one for the lane. Lock 0 is the gate, and
lock 1 is shard 0. Positive action is a pending acquisition, negative
a release. The absolute action is the lock number plus one. Held is a
bitmask indexed by lock number. A pending waiter tag should appear in
the corresponding queue until the unlocker detaches it for handoff.
Compare claims across captures before interpreting an unchanged stack.
The script reads live memory and its offsets are specific to this build.
