# Two-node durable counter recovery

The question is whether a 9P client can recover a write whose reply it never
received, and what another client sharing the machines experiences meanwhile.

## Run from limb

Build the usual project and tests/io/countercut first. From the Nervous root,
choose a fresh output file and a trusted LAN peer accessible through rcpu.
The TCP service binds ephemeral ports on the supplied numeric IPv4 address.
Use this fixture on a trusted network. It serves disposable data over plain 9P.

```rc
rc bench/counter-recovery/run.rc 192.168.1.6 /tmp/counter-measurements.txt
```

The driver builds a fresh native stock runtime on the peer and runs five
trials. It creates its own /tmp directory on each host and private /srv on
limb. A successful driver run removes both work trees. A failed trial leaves
the paths in its diagnostic. On a host with Python, run
`python3 report.py counter-measurements.txt` to verify the sample sequence
and summarize the trace. This is an optional LAN regression, independent of
the single-machine suite.

## What a pass establishes

Two ordinary counter services run as separate Nervous VMs on zombie. Each has
its own lock, journal and TCP listener. Limb mounts both. For the target,
countercut reads the complete Rwrite for client 17, sequence 1, then closes
the connection without passing that reply to the kernel mount client.
The submitter gets a write error and leaves its outbox entry pending.

The fixture sends interrupt to the target's private launcher note group,
waits for it to exit, checks for surviving Nervous, lock or nvport processes
with its log open, and restarts the same state directory on the same address.
A fresh client reads 1 before retry, resumes its pending operation, receives
17:1 ok and reads 1 again. The peer compares the journal byte for byte with
the single 25-byte record saved before restart.

On the sibling mount, a C process issues a pread of value every 20 ms with one
request outstanding. It checks every reply. The schedule is absolute, so late
reads remain visible and a stalled reader can catch up. The observer finishes
and unmounts before the sibling stops. It exercises a separate service on the
same host, not another actor inside the target VM.

All timestamps come from limb's fastticks. Recovery starts when limb requests
restart after confirmed shutdown. It includes control-file polling via rcpu,
stock source launch, reconnect, mount and the successful read. No cross-host
clock subtraction is used. The replay confirmation is timed separately.
Sibling phase boundaries use the scheduled time of each read. During runs
from issuing the original update through confirmation of its replay. The main
latency is scheduled time to completed reply, including delays issuing reads.
An issued-to-reply percentile is also available in the report.

## Initial hard termination on the unguarded runtime

In the initial trial a kill note to the launcher's note group prevented
orderly shutdown. The launcher exited. Seven target Nervous processes with
independent note groups remained on zombie with the target log open. Helper
fd listings showed the target counter.lock still open. The replacement failed
to acquire it. Scheduler and port rforks in lib/sched.c and lib/port.c use
RFNOTEG. A launcher's disappearance therefore cannot certify service exit.

After explicitly removing only the trial's surviving processes by verified
open descriptor, the same endpoint restarted. The original pending client
read 1, retried 17:1 and saw one increment. Its journal remained identical.
See hard-stop.txt for wire, client, launcher and journal evidence. This pilot
is excluded from interrupt-path latency statistics. The benchmark does not
silently reap workers or bypass the lock to make a trial pass. The guarded regression below covers this failure on the updated runtime.

## Limb to zombie, December 10, 2026

Ten successful trials, in two batches of five, on the stock arm64 client
environment and amd64 server. No AVL insertion prototype was enabled.
The timing distribution includes every measured trial, including the slowest.
Data is in limb-zombie.txt. Run report.py on that file for per-trial recovery
intervals.

| Client observation | Median | Range |
|---|---:|---:|
| Original update issued to reported error | 32 ms | 28-84 ms |
| Reported error to first successful mounted read | 210 ms | 185-603 ms |
| Restart requested to first successful mounted read | 129 ms | 104-499 ms |
| Restart requested to confirmed replay | 162 ms | 137-531 ms |

The independent mount completed all 3270 scheduled reads with the expected
value. These are pooled scheduled-to-reply latencies in milliseconds.

| Phase | Reads | p50 | p95 | p99 |
|---|---:|---:|---:|---:|
| Before issuing the update | 1510 | 4.76 | 58.04 | 75.57 |
| Issue through replay confirmation | 166 | 5.15 | 272.75 | 383.35 |
| After confirmation | 1594 | 4.85 | 66.45 | 162.86 |

The highest recovery-period latency came from one read in trial a-m2. It
started on time and took 397.6 ms. The next was issued 377.7 ms late and took
5.6 ms. With 166 samples, nearest-rank p99 is the second slowest observation.
This establishes that a user could see a stall; it does not locate the stall
or establish that restarting the other server caused it. A larger comparison
with matched no-restart windows would be needed for that attribution.

The main operational finding in this unguarded baseline was the failure to release service ownership
after a hard owner death. Preserve the exclusive lock. A replacement must
not start until the previous generation can no longer serve or write.


## Guarded service ownership

The counter launcher now uses `nervous -J`. The public launcher stays in its
caller's note group. The VM, schedulers, collectors, timer, I/O helpers and
actor-opened ports run in a new group. DEL is forwarded to the VM alone, so
the ordinary stop, drain and join path remains available.

Two processes sit outside the VM group. The launcher waits for the VM. A
watcher blocks on a pipe whose other end belongs only to the launcher. VM
exit wakes the launcher; launcher death closes the pipe in the kernel.
Neither process retains an inherited listener, service lock or data stream.
At teardown the watcher signals the service group and uses process control
files to terminate remaining members. An inherited descriptor provides an EOF
witness across forks of runtime helpers. It is closed before exec of a native
driver, which the final group census still covers. While the service runs the
watcher neither polls nor scans /proc. A native driver that deliberately
detaches into a new note group is outside the contract. This guard handles
process death, not VM hangs, disk loss, or machine failover.

Run the failure matrix from the Nervous root on limb.

```rc
rc bench/counter-recovery/run.rc 192.168.1.6 /tmp/guarded-counter-results.txt mixed
```

The five trials kill the outer launch group, kill the actual VM via its ctl
file, kill just the waiting launcher, kill the outer group again, then use
the normal interrupt path. Each trial snapshots the target VM, launcher,
watcher and current private group members before the fault. The independent
probe checks the original PIDs and a fresh group census before the new
server starts. It does no cleanup. The journal and client checks are the
same as the baseline. Omitting `mixed` retains the original interrupt-only
workload. Compare matching failure modes if making latency claims.

### Verified on limb and zombie, December 10, 2026

All five mixed-mode trials passed with a fresh 6c build on zombie. Each
captured the launcher, watcher, VM and seven other group members. All ten
PIDs disappeared in each case. The replacement served value 1 before replay
of 17:1, returned ok, and preserved the journal byte for byte. No manual
reaping or lock removal was performed. The independent sibling mount
completed all 1655 scheduled reads. From limb's restart request, medians
were 116 ms to the first read and 145 ms to replay confirmation. These five
trials mix fault types and ran alongside a local suite. They are acceptance
evidence and do not isolate the guard's performance cost. See
[raw samples](guarded-limb-zombie.txt) and [process checks](guarded-outcomes.txt).

The full normal regression suite passed independently on limb (arm64) and
zombie (amd64), including the four-scheduler owner-death cases and the blocked
native port driver. The hard group fault targets the private rc launch group
containing the external 9front lock command. The single-process faults
target Nervous's launcher and actual VM. Terminating only an unrelated
parent shell or only the external lock utility is not a service stop.

## Automatic local restart

From the built project root on limb, run one trial with a fresh output path.

```rc
rc bench/counter-recovery/run.rc 192.168.1.6 /tmp/auto-counter-$pid auto
```

The peer starts one local `nvrestart` on zombie. The fixture waits for limb to confirm the lost reply, snapshots the single journal record, then kills the actual counter VM. No client or test command starts the replacement. The fixture observes generation two announcing the original address. The client remounts, reads 1, resumes its outbox, gets `17:1 ok`, and reads 1 again. It checks that the journal bytes match. It then interrupts the supervisor, verifies the replacement exits, and exercises startup failure against a separate corrupt journal.

On December 11, 2026, an arm64 limb client and an amd64 zombie server passed all of these checks. The target VM changed from PID 2886900 to 2887293 under the same launcher, PID 2886878. The old group disappeared. The first generation failed, the second ran, and operator stop ended the second. Two allowed retries gave three `invalid_counter_journal` failures and no bound address in the startup test.

The independent sibling answered all 331 scheduled reads. From limb's request to inject the crash, it took 236 ms to the first mounted read of 1 and 272 ms to the replay acknowledgement. These timings include fault injection, restart, polling and remount. This single trial checks behavior and supplies no latency bound. [Raw observations](auto-limb-zombie.txt) · [Supervisor manual](../../man/1/nvrestart).
