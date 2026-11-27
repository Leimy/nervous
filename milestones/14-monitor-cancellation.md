# M14 — Monitor cancellation

A watcher can release a pending monitor with `demonitor(ref)`. Its boolean result reports whether this call removed a registration. It works with the Ref returned by either `monitor(pid)` or `spawn_monitor`.

| State at the call | Result | Effect |
|---|---|---|
| Caller owns a pending registration for this Ref | `'true` | Releases the notice and its mailbox credit immediately. Target exit cannot deliver that notice. |
| Target retirement already queued the notice | `'false` | The notice keeps its FIFO position and remains available to receive. |
| Another watcher owns the Ref, or it is unknown, consumed or already cancelled | `'false` | No registration or mailbox changes. |

A non-Ref argument faults the caller with `bad_argument`. A false result alone cannot establish that a notification exists. Correlate messages using the Ref and PID.

## Implementation and coverage

The scheduler serializes cancellation with registration and target retirement under the machine gate and all owner shards. Cancellation scans the pending registrations, checks both the watcher PID and Ref value, unlinks the matching entry, returns its reserved words and frees its fragment. It never scans the mailbox. Its worst-case cost grows linearly with the number of outstanding registrations on the machine.

The core process regression forces each ordering. It checks immediate recovery of the ten reserved words, fragment balance, owner-only cancellation, repeated cancellation, type checking and delivery at exact capacity when retirement wins. The source regression races cancellation against child exit across 32 fresh monitored children, uses an independent monitor as the completion signal, and checks the result against the actual mailbox contents. The aggregate runs this at one, two and four schedulers. Bytecode regressions cover round-trip disassembly, guard exclusion, register initialization and hostless execution.

From the project root run `mk tests && rc tests/run.rc`. The [9front acceptance checkpoint](../bench/runs/m14-acceptance/summary.txt) records the three GC modes, shard smoke and benchmark captures.
