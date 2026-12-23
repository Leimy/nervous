# Apple Silicon JIT on saved bytecode

The ARM64 JIT changes the result on Foggy Forest. Warm Part One ran
21.54 times as fast as the standalone interpreter. Part Two ran 15.00
times as fast. Each had a lower median than Erlang in all eight matched
blocks. The other six cases ran fastest with the standalone interpreter.

## Warm task time in milliseconds

| Case | Answer | Interpreter | JIT binary off | JIT binary on | Erlang |
|---|---:|---:|---:|---:|---:|
| Arithmetic 7M | 14000000 | 4.897 | 5.002 | 5.154 | 16.584 |
| Arithmetic 70M | 140000000 | 48.541 | 49.412 | 51.069 | 165.681 |
| Prime-count 250k | 22044 | 16.483 | 19.411 | 21.744 | 29.826 |
| Prime-count 1M | 78498 | 82.040 | 94.309 | 104.383 | 210.162 |
| Forest 1 | 327 | 5.385 | 5.252 | 0.250 | 0.360 |
| Forest 2 | 1242 | 62.466 | 65.247 | 4.163 | 6.314 |
| One local ring | 400000 | 53.139 | 54.202 | 54.392 | 308.406 |
| Eight local rings | 400000 | 53.669 | 54.502 | 55.106 | 308.786 |

Each Forest part published five sites. Over five trials per block,
the loop JIT charged 8,655,814 of 8,742,075 reductions for Part One
and 169,421,446 of 169,637,410 for Part Two. Dispatch counts can
change at native exits. Part One used five collections per trial
with generated code and 22 with the interpreter.

On the **first task** after loading, Forest 1 took 0.360 ms with the
JIT and 0.378 ms with Erlang. Forest 2 took 4.290 and 6.224 ms.
These medians include on-demand Nervous compilation. They exclude
process startup, module loading, verification, JIT setup and result
printing. Erlang can compile during module loading. Timings do not
measure launching a CLI from the shell.

The integer and ring workloads published zero sites. The interpreter
already specializes counted loops and divisor tests. For prime-count
to one million, building in JIT support added 12.269 ms at the medians
and enabling it added another 10.074 ms. This separates two costs
without assigning them to specific instructions. The [follow-up](../m42-probes/README.md) measured repeated probes
and kept ordinary calls and returns in the fast interpreter. These tests say little about multicore throughput,
large messages, storage or distributed services.

## Method

Apple Silicon, macOS 27.2.1, Apple Clang 21.0.0 at -O2, Plan9port
1f139691 and Erlang/OTP 29.1.2 with its JIT and `+S 1:1`. Both
Nervous executables used one scheduler, 1,000 reductions per slice,
inline GC and the same saved images from limb. No native pack.
The JIT run enabled loops and AVL with the usual direct, nested and
paired calls. Child resumption stayed off. The off control used
that exact binary with both compilation switches set to zero.

The [first comparison](../m42-darwin/README.md#measurement-boundaries)
describes the tasks and I/O differences. Both Forest programs read
and build the same grid inside the timed region. Nervous receives
an open regular file. Erlang opens the path. Nervous times root
spawn through scheduler completion. Erlang times the task inside
a newly spawned process. Each Nervous trial starts a new scheduler
with the same loaded module and any code generated during the block.

Two shuffled runs used four blocks each, balancing the order and
immediate predecessors of the four engines. Each block used a new
process per engine and workload. Medians pool the last four of five
trials per block, giving 32 warm samples and eight first tasks per
engine and case. All 1,280 answers matched their expected values.
Reductions and sends matched across all three Nervous modes.

[First trials](mac.tsv) · [First counters](summary.txt) ·
[Repeat trials](repeat.tsv) · [Repeat counters](repeat.txt)

## Reproduce

Follow the [Mac build and fixture instructions](../../../platform/darwin/README.md#arm64-jit)
with the original private grid. Run from the build subset root.

```sh
run=$(mktemp -d)
python3 bench/m42/compare.py build/darwin/nv-darwin cases cases/forest.txt \
    --jit build/darwin/nv-darwin-jit --seed 42 >"$run/mac.tsv" 2>"$run/summary.txt"
python3 bench/m42/compare.py build/darwin/nv-darwin cases cases/forest.txt \
    --jit build/darwin/nv-darwin-jit --seed 43 >"$run/repeat.tsv" 2>"$run/repeat.txt"
python3 bench/m42/jit-report.py "$run"
```
