# Four-scheduler actor deadlines on zombie

On November 30, 2026, zombie (9front/amd64, 16 logical CPUs) ran the same four-shard deadline workload used for limb. Both arms were built locally with 6c and 6l. The baseline was the scheduler before the timer service, reconstructed using the parent directory's runtime.diff. The candidate used the integrated default. Source and executable hashes are in validation.tgz.

Each of four actors requested 128 successive receive timeouts. Each duration had one excluded warmup pair and 12 counterbalanced measured pairs, giving 6,144 measured expiries per arm and duration. All measured wakes came from actor deadline expiry. The benchmark recorded no steals. Lateness is time past the requested deadline. CPU includes the schedulers and their timer helpers.

| Timeout | Runtime | Pooled p95 late | Pooled p99 late | Median CPU per wake | Median wakes/s |
|---|---|---:|---:|---:|---:|
| 2 ms | Timed semaphore | 8.285 ms | 10.036 ms | 34.14 µs | 397 |
| 2 ms | Timer service | 0.152 ms | 0.183 ms | 53.21 µs | 1,841 |
| 20 ms | Timed semaphore | 0.191 ms | 0.256 ms | 20.21 µs | 198 |
| 20 ms | Timer service | 0.218 ms | 0.253 ms | 39.59 µs | 198 |

The service cut pooled short-deadline p99 lateness by 9.853 ms. All 12 short-deadline pairs improved at p95 and p99. At 20 ms, p99 favored the service in six pairs and p95 favored the baseline in all 12. CPU per expiry increased at both durations. Wake throughput here measures how fast these actors repeat their timers. It does not measure general actor throughput under CPU load.

## Verification and evidence

The lifecycle check ran 20 helper lifetimes. For the additional group-DEL check, four actors armed 60-second deadlines. The harness observed all four sleeping helpers, delivered a group interrupt, checked the interrupted machine result and zero expiries, and verified that all four scheduler PIDs and all four helper PIDs disappeared from /proc.

The suite runs used a clean native build, in normal, inline GC-stress and offloaded GC-stress modes. validation.tgz contains the build, suite and shutdown logs. samples.tgz contains raw benchmark observations including warmups. After extracting it, run python3 report.py runs to regenerate analysis.txt. The fourdel.rc driver runs on amd64 in a scratch directory with fourdel.c and the built checkout in project/.
