# Arithmetic block on zombie (9front/amd64)

Matched native 6c builds on zombie ran the same saved module as limb (SHA-1 3f9d6aee0e7eab515690602f6d4abe4e389c7c30). Both used one scheduler. The prototype applied the parent directory's runtime.diff. series.rc ran one warmup pair and 24 measured pairs per size, alternating build order and checking the single worker's reply. The elapsed-nanoseconds-per-message field equals elapsed wall time because each trial sent exactly one message.

| Iterations | Baseline median | Prototype median | Speedup | Paired wins |
|---:|---:|---:|---:|---:|
| 700,000 | 20.836 ms | 2.594 ms | 8.03× | 24/24 |
| 7,000,000 | 211.219 ms | 25.126 ms | 8.41× | 24/24 |

All 100 invocations, including warmups, had zero collections. Baseline and block had identical dispatch and reduction counts at both sizes (5,603 and 5,600,104 for short, 56,003 and 56,000,104 for long). The differential checks for peer progress, boxed transitions, overflow faults, negative indices and a floating accumulator passed. The full normal regression suite passed on the native prototype build.

On limb the long run was 90.911 to 6.385 ms (14.24×). The Erlang reference in the parent report was 16.203 ms on the Apple Silicon Mac. There is no same-host Erlang measurement for zombie in this run.

Run python3 audit.py beside trials to audit timing and scheduler counters. build and suite logs, hashes, and differential output are in validation.tgz. Use the fixture, patch and reproduction steps in the parent directory.
