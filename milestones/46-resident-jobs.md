# M46 Resident job services

## First acceptance

A job service on zombie continues to dispatch its accepted queue when
limb disconnects. A new client retrieves the results from the same
writer. [Run a service](../docs/jobs.md#keeping-a-writer-online) or
[inspect the LAN evidence](../bench/runs/m46-jobs/resident.txt).

[The M45 writer](45-durable-jobs.md) already owned its journal, worker
and FIFO. Previously the stream launcher stopped the writer when the
session ended. The resident VM starts it once. Each authenticated gate
hands off a fresh input and output pair. `jobservice.attach` exports the
existing actor until that session ends. `jobservice.listen` retains
the original one-session lifetime.

## What the test proves

1. Start the SSH listener and owner on zombie. Return from the startup
   CPU session before dialing. The writer has four slots and a single
   worker. Submit 46011 through 46014 from limb. Check that the first
   is running and the other three are queued. Independently check that
   the first callback has entered, the attempt witness is still empty
   and the server journal has exactly five 256-byte frames.
2. Hang up the actual TCP conversation. The worker cannot complete
   until the owner observes session loss and rechecks all four states.
   Only then does the owner release the first callback. A separate
   ordered witness records each attempt before it can return a result.
   No client or CPU command releases the worker.
3. Before dialing again, inspect zombie. Require the original VM PID,
   listener PID and endpoint, no SSH receiver, all four local results,
   zero occupied slots, the ordered witness and 12 journal frames.
   Save the journal and witness for byte comparisons.
4. Start a fresh client VM on limb. Check the results 121, 144, 169 and
   196 on attempt one. Repeat the first submission and require receipt
   one. Reject a changed body. Recheck all results and compare the files.
5. The test owner stops the writer after the second session. Audit both
   handshakes, receiver and VM processes, and the listener shutdown.
   The runnable example continues accepting sessions.

## Reproduce

Run on limb from the project root. Provide the existing
[M33 receiver](33-authenticated-streams.md) and zombie's numeric address.

```rc
mk nervous
rc tests/io/resident-jobs.rc `{pwd} /tmp/nervous-resident-$pid
rc tests/io/hybrid-peer/lan.rc 192.168.1.6 /tmp/nervous/nvssh-accept -resident
```

The [local driver](../tests/io/resident-jobs.rc) tests source and
four-scheduler saved bytecode using a normal disconnect over local pipes.
The [LAN driver](../tests/io/hybrid-peer/resident.rc) exercises a hard
disconnect over two pinned SSH sessions and a native 6c build. It runs
in the default LAN regression and under `-jobs` as well as `-resident`.

All 592 ordinary checks on limb and the full LAN regression passed.
The focused local driver also passed with forced GC.
A separate smoke check sent a malformed
stream to the example, then submitted two squares, retrieved 144 and
361 and recovered the first receipt on a duplicate submission.

## Scope

One authenticated client identity can reconnect sequentially. The job
service still has one writer, one worker and one ID space. Existing
deadline, retry, uncertainty and retirement rules apply. Concurrent peer
isolation and unattended process restart remain separate steps.
No shell commands are accepted as jobs.

## Forge

The [build worker](../docs/jobs.md#forge-build-worker) accepts one
fixed build operation. A trusted operator first stages a checked
snapshot through rcpu. Only its numeric slot and the build tag cross
the Nervous job interface. The resident writer journals the outcome
and keeps the complete log on the worker for separate collection.
The original job service still defaults to jobs@zombie. The Forge
launcher passes jobs@forge and client@limb explicitly.

The [worker comparison](../bench/runs/m46-jobs/forge.txt) verified
offline completion and reconnect on Forge. The first run missed the
9P backlog deadline under load. After host timing recovered, the
ordinary suite passed all 592 checks on Forge and zombie. Forge took
4.0% less time overall in that pair. Zombie built faster in all three
additional clean builds.

## Paired worker acceptance

[One submission from limb](../docs/jobs.md#paired-builds-from-limb)
stages one snapshot and records separate receipts for the Forge ARM64
and zombie AMD64 workers. Both completed the full suite after the
submitting clients exited. A second run included an explicit Forge
tunnel disconnect. Collection checked both logs and all 592 checks per
worker. [Timings and repeat procedure](../bench/runs/m46-jobs/paired.md)

The desktop compatibility check rebuilt both Apple Silicon executables
from current sources with Clang and fresh bytecode from limb. The
[Mac checks](../platform/darwin/README.md#arm64-jit) passed in both
modes, including the GC, fairness, native execution and fallback probes.
Forest returned 327 and 1242 with identical reduction counts in each mode.
This covers the one-scheduler saved-bytecode runner. The build workers
use the full 9front runtime.
