# M42 single-scheduler comparison

Apple Silicon Mac, Apple Clang 21.0.0 at -O2, Plan9port 1f139691,
Erlang/OTP 29.1.2 ARM64 JIT with `+S 1:1`. The reference guest was
limb on 9front/arm64. Both Nervous builds used the ordinary interpreter
with its verified counted-loop optimizations and inline GC. Neither
loaded a JIT or a native pack. The compiler on limb produced the same
saved images for both machines from revision bf0e37a.

## Median elapsed milliseconds

| Workload | Answer | Limb | Mac Nervous | Mac Erlang | Faster on Mac |
|---|---:|---:|---:|---:|---:|
| Arithmetic 7M | 14000000 | 6.5 | 5.498 | 18.440 | Nervous 3.35x |
| Arithmetic 70M | 140000000 | 70.5 | 53.037 | 174.990 | Nervous 3.30x |
| Primes to 250k | 22044 | 29.0 | 18.207 | 32.351 | Nervous 1.78x |
| Primes to 1M | 78498 | 143.0 | 91.127 | 212.251 | Nervous 2.33x |
| Forest 1 | 327 | 12.0 | 5.716 | 0.394 | Erlang 14.51x |
| Forest 2 | 1242 | 136.5 | 72.697 | 6.865 | Erlang 10.59x |
| One ring | 400000 | 172.0 | 60.940 | 339.883 | Nervous 5.58x |
| Eight rings | 400000 | 174.5 | 57.961 | 353.543 | Nervous 6.10x |

[Mac trials](mac.tsv) and [limb trials](limb.tsv) include warmups.
Answers matched across all engines. The two Nervous runtimes also
matched reductions and sends in every case. Eight rings sent 440,096
messages and consumed 8,042,609 reductions. Timings include setup
of every ring, circulation, stop propagation and result delivery.

Nervous has specialized interpreter paths for counted integer loops,
including a paired divisor check. These tests exercise those paths.
Forest spends much more time on general bytecode, grid operations and
list traversal. The [follow-up](../m42-jit/README.md) measures the native Mac JIT. The ring
numbers describe tiny messages between local actors at one scheduler.
They say little about larger payloads, multicore contention or remote RPC.

## Measurement boundaries

The [Mac driver](../../m42/compare.py) uses four blocks per workload,
shuffles workloads with a fixed seed, alternates which engine goes first
and discards trial zero in each five-trial block. Medians use 16 samples.
A fresh Nervous scheduler uses a verified module and 1,000 reductions
per slice. Timing starts immediately before root spawn and ends on
scheduler completion. Each Erlang trial runs in a fresh process. It
times the task inside that process. Startup, module loading, verification
and printing fall outside these warm timings. Both arithmetic cases
spawn a worker. Both prime cases test divisors from two. One ring uses
ten actors for 40,000 laps. The eight-ring case uses the previous
[manyrings fixture](../independent-rings/README.md).

Forest includes reading the same 141 by 141 grid with 1,316 trees,
building the grid and searching it. Nervous starts with an open file
and reads through actor messages. Erlang uses file:read_file and
binary:split. These are whole-program comparisons for that task.
The original puzzle input stays private.

The [limb driver](../../m42/limb.rc) uses stock `-s` timing, discards
one warmup and takes eight trials. It includes scheduler initialization
and reports whole milliseconds. This comparison combines compiler,
OS, CPU scheduling, I/O and VM differences. It cannot assign the
difference to virtualization alone.

## Reproduce

Follow the [build instructions](../../../platform/darwin/README.md).
On limb, with saved cases in `$cases`, run the guest control.

```rc
rc bench/m42/limb.rc /tmp/nervous-m42-time-$pid $cases input >limb.tsv
```

On the Mac, put limb.tsv beside mac.tsv. The reporter checks answers,
reductions and sends before printing medians.

```sh
python3 bench/m42/compare.py build/darwin/nv-darwin cases cases/forest.txt >mac.tsv
python3 bench/m42/report.py .
```
