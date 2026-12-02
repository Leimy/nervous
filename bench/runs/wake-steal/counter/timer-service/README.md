# Deadline helper on limb at 450 requests/s

The deadline helper reduced scheduled-slot-to-reply p99 from 13.380 ms to
4.413 ms. All 24 matched pairs improved. The fixed offered rate limits
throughput to about 450 replies/s.

| Metric | Current | Timer helper |
|---|---:|---:|
| Median trial throughput (replies/s) | 449.00 | 449.87 |
| End-to-end p50 (ms) | 4.861 | 2.082 |
| End-to-end p95 (ms) | 10.959 | 3.520 |
| End-to-end p99 (ms) | 13.380 | 4.413 |
| Due-to-issue p99 (ms) | 10.521 | 1.350 |
| Issue-to-send p99 (ms) | 4.918 | 0.242 |
| Send-to-reply p99 (ms) | 3.983 | 3.350 |

Each client had one scheduler, two lanes and one guest-local TCP session.
Each trial used fresh journals, the same four-scheduler baseline server and
480 scheduled operations. Only the client executable varied. The baseline
includes the direct collector wake change. Sender assistance was outside
this experiment. The saved module SHA-1 was
3270d9407e8f61e4dce7a2bf56d85bfd783dc313. Binary hashes are in the archive.

The first pair warmed up both arms. The 24 measured pairs used balanced
order and supplied 11,520 replies per arm. The 95% paired bootstrap interval
for the pooled p99 difference was −10.171 to −8.521 ms. Of 11,496 issue gaps
per arm, two baseline gaps and zero prototype gaps reached 15 ms. The maxima
were 72.137 and 13.323 ms. The experiment measures pacing and end-to-end
latency at a fixed load. It does not measure saturation throughput or CPU cost.

## Mechanism

The patch gives each scheduler a lazily created timer proc. The owner
publishes its earliest deadline and parks on its existing semaphore. The
helper sleeps using ordinary 9front sleep, rechecks monotonic time, claims
the still-current deadline atomically and releases the semaphore. The
scheduler checks its own indexed heap and the actor rescans its mailbox.
An obsolete wake is therefore harmless. An earlier rearm or shutdown can
interrupt the helper. A process-private note jump target covers the interval
between the final request check and the sleep syscall. Shutdown waits for
the helper's final credit. The prototype requires no kernel changes.

The isolated scheduler cases cover timer/message ordering and queue
accounting. The timercheck probe covers earlier replacement of a 60-second
sleep, cancellation, delivery before park, prompt shutdown during sleep
and disappearance of the helper PID, repeated for 20 service lifecycles.

## Reproduce

For this historical comparison from the integrated source, first revert [default/runtime.diff](default/runtime.diff) in a disposable copy with `patch -R -p1`. Use that tree as the pre-service baseline before applying the prototype patch. [Integrated default results](default/README.md)

1. Save the current guest executable as base. Apply timer.patch with
   patch -p1 in a scratch copy of that same source tree. Build with mk
   tests on limb and copy the resulting nervous to timer.
2. In a fresh directory containing base and timer, compile the stock
   bench/counter-load.nv once with base -L /absolute/project/lib -c and
   the source path, redirecting stdout to program.nvb. Copy measure.rc
   and orders.rc into the directory and run rc measure.rc 450.
3. Run python3 report.py RESULTS /absolute/project/bench/counter-load-report.py
   450 on the host. The report uses the existing auditor to verify IDs,
   due slots, results, generations and journal contents. To reproduce the
   published analysis, unpack samples.tgz into an empty RESULTS directory.
4. In the patched scratch tree, copy timercheck.c into lib. On limb, from
   lib, run 7c -FTVw timercheck.c and then
   7l -o timercheck timercheck.7 port.7 process.7 pattern.7 exec.7 value.7 vm.7 verify.7 bytecode.7 gc.7.
   Run ./timercheck, then rc tests/run.rc from the project root.
