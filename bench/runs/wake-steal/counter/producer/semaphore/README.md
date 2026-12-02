# A 1 ms semaphore timeout on arm64 limb

A standalone 9front C process reproduced the [18.077 ms idle wait seen in Nervous](../README.md). It called `tsemacquire(&sem, 1)` on a zero-initialized semaphore with no releaser. Every call returned zero, the timeout result.

| Back-to-back kernel calls | Calls | Median | p99 | Maximum | At least 18 ms |
|---|---:|---:|---:|---:|---:|
| Empty semaphore, untraced | 4,000 | 9.989 ms | 12.684 ms | 20.014 ms | 2 |
| Empty semaphore, traced | 4,000 | 9.990 ms | 12.668 ms | 21.122 ms | 1 |

The 21.122 ms sample had 17 kernel sleep episodes. It spent 21.078 ms blocked and 0.014 ms ready for CPU. Nine of the 4,000 traced calls lacked a complete ordered sleep/ready/run sequence. They contribute to wall-time statistics only. The longest sample had a valid sequence. The elapsed clock was fastticks, and samples were buffered until the run finished. Reads of the third /dev/cputime field bracketed each call and observed CPU 0 coarse time from the process's start. Each of the three calls above 18 ms spanned a 20 ms advance in that field.

## Tick accounting

On limb, /sys/src/9/port/sysproc.c (tsemacquire) samples MACHP(0)->ticks immediately before and after each tsleep. It converts that iteration's tick difference with TK2MS and debits it from the remaining timeout. At HZ=100 (/sys/src/9/arm64/dat.h), one tick represents 10 ms. A 1 ms sleep frequently costs zero ticks on this clock, so the empty-semaphore path asks for another 1 ms sleep. A tick falling between iterations can escape both snapshots. The ordinary sleep syscall in sysproc.c calls tsleep once.

The phase experiment detected an advance in /dev/cputime and targeted five offsets after it. Each of 40 blocks shuffled all combinations of phase and operation. The table gives medians of 40 observations per cell. The first two timing columns come from the untraced run. Sleep counts come from a separate traced run of the same design. These approximate phase targets are measured after detecting the edge, without real-time scheduling guarantees.

| Target offset after tick | Empty semaphore, 1 ms timeout | Ordinary sleep(1) | Sleep episodes per semaphore call |
|---:|---:|---:|---:|
| 0.2 ms | 10.05 ms | 1.27 ms | 8 |
| 2.2 ms | 8.80 ms | 1.27 ms | 7 |
| 4.2 ms | 6.09 ms | 1.27 ms | 5 |
| 6.2 ms | 3.81 ms | 1.27 ms | 3 |
| 8.2 ms | 2.36 ms | 1.27 ms | 2 |

The precredited semaphore returned one and consumed exactly one credit. The zero-timeout control returned zero immediately. Neither control slept in the traced phase run. Back-to-back empty calls tend to begin just after a tick because the previous call waited for one. Their latency distribution describes that workload, not arrivals at arbitrary times.

## Change only the accounting rule

A second C program repeats sleep(1), recording the same monotonic timestamps and coarse tick readings in both arms. One arm ends when an iteration records a tick advance, matching the kernel debit rule for a 1 ms budget. The other ends when at least 1 ms of monotonic time has elapsed since the start. Each arm ran twice for 2,000 samples in elapsed/tick/tick/elapsed order.

| Userspace model | Median | Maximum | Sleeps in 4,000 calls |
|---|---:|---:|---:|
| Per-sleep tick debit | 9.996 ms | 31.277 ms | 32,893 |
| Monotonic elapsed time | 1.271 ms | 1.773 ms | 4,000 |

In the tick arm, 28,893 sleeps charged zero ticks. In its longest call, every individual sleep took at most 1.277 ms. The coarse clock advanced by three ticks over the measurement, and only one tick landed inside a charged interval. The extra userspace clock reads enlarge the gaps between observations, so the model's tail frequency does not estimate the syscall's tail frequency. The experiment identifies the retry mechanism and shows how a second tick period can be lost. The guest kernel's internal before/after tick values for the original Nervous call were not recorded.

## Reproduce

Copy [semtime.c](semtime.c), [replay.c](replay.c) and [run.rc](run.rc) into a fresh directory on arm64 9front and run `rc run.rc`. It builds both binaries with 7c/7l. The traced runs open /proc/trace and enable tracing only on the benchmark PID. Run the small untraced case directly with `./semtime natural 100 plain`.

Unpack [the raw measurements](samples.tgz), then run [analyze.py](analyze.py) with the unpacked directory as its argument. Wall and scheduler times in the tables on disk are nanoseconds, coarse tick readings are milliseconds, and phase offsets are microseconds.
[Cross-machine measurements and short reproducer on zombie](zombie/semaphore-analysis.md)
