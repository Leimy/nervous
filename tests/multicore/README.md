# Multicore fixtures (milestone 10)

Source fixtures that check milestone 10's required tests by their root value, so they run under the plain CLI at any `-p N`. `tests/run.rc` runs each at `-p 1`, `-p 2` and `-p 4`; `-p 1` exercises the same code with the lock off and pins the fixture itself (a fixture that fails at `-p 1` is a fixture bug, not a multicore one). Missing replies are diagnosed by scheduler deadlock when the remaining processes have blocked. Timing semantics and wake eligibility have separate deterministic tests.

| file | required test | property | pass value | failure values |
|---|---|---|---|---|
| `order.nv` | 2 | per-sender message order across schedulers (D036, D081) | `'ok` | deadlock (the receiver exited with `${'order_violation, pid, seq}`) |
| `migrate.nv` | 3 | PID and heap stable across steals (D083) | `'ok` | `${'pid_changed, n}`, deadlock if workers finish without reporting |
| `exitstorm.nv` | 6 | exit during cross-scheduler traffic; dead-pid sends dropped, none lost, no fault (D037) | `${'done, 20000}` | deadlock or a `fault` line; `-s` `sent + dropped` not equal to `k*n + k` (a send neither accepted nor counted dropped) |

Each file's header comment says how to run it by hand with other sizes and what `nervous -s` should show.

## What these prove and do not prove

- `order.nv` checks the D036 guarantee end to end, with three senders on (at `-p 4`) up to three different schedulers and a receiver whose `'hello` registration lets `'m` messages queue behind unmatched candidates first. It does not check anything about relative order *between* senders, which D036 does not promise.
- `migrate.nv` compares each worker's `self` at the end of its churn against the PID its parent got from `spawn`, so a steal that changed identity, or corrupted the register holding `me` across a heap move, fails it. It does not by itself prove steals happened: check `steals N taken` in `-s`, which at the default sizes is non-zero at `-p 2` and `-p 4` in practice but is scheduling-dependent, so the suite does not assert it.
- `exitstorm.nv` proves the sender side of exit-during-traffic: no flooder faults or hangs when its target dies, and every post-exit send is counted as dropped. It cannot see fragment leaks from source; that check is `nvschedmemory` after stop, which needs a C fixture (below).

## Regression commands

From the project root on 9front, run `mk tests && rc tests/run.rc`. The suite includes:

- The deterministic idle/wake barrier in `tests/process/schedtest` (both lock modes).
- The DEL/no-orphans check in `rc tests/multicore/del.rc`. It uses a private note group, requires a live collector observation, and checks the group twice after exit.
- The source-level exitstorm above and `tests/multicore/exitstormtest tests/multicore/exitstorm.nv`, which also checks send totals, process outcomes, empty mailboxes/adopted lists after join, and balanced fragment allocations and frees after teardown. Only the accounting binary includes the fragment counters.

- Required test 5 runs in `tests/process/schedtest` as `timersend`.
  A logical clock and two semaphores order a real remote send against
  the owner's pre-dispatch expiry poll. A FIFO helper keeps the receiver
  from rescanning until both effects can be checked. In both lock modes
  the receiver is enqueued once, loses its timer index, and returns the
  matching message. The existing `ptest` covers deferred wake while the
  receiver is still on CPU, plus migration and reblocking.

## M12 local monitors

`monitor.nv` registers before releasing each target, matches by Ref, and checks FIFO order and normal, fault, explicit exit and stale-PID outcomes. The aggregate runs it at N=1/2/4. The core process suite covers reserved mailbox credit, remote wake, allocation failure, slot reuse and shutdown accounting.

## M13 immediate child exit

`tests/multicore/spawn-monitor.nv` checks monitored spawn at one, two and four schedulers. The scheduler fixture also forces the child to exit between consecutive parent instructions and checks rollback when the parent cannot reserve a notification. Both run through `rc tests/run.rc`.

## M14 monitor cancellation

`demonitor.nv` checks cancellation before and racing child exit and uses a second monitor to establish that retirement completed. The core process fixture forces both orderings and checks restored capacity and fragment counts. The aggregate includes both tests.
