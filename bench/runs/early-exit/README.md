# Verified searches with an early exit on limb

Prime-count through 250,000 took **59.41 ms** with verified early-exit loops. That is 0.59 ms below the 60 ms target. The previous fixture-specific C block took 63.18 ms in this session and 60.36 ms in the earlier experiment. Both compute 22,044 primes using the same bytecode. The verifier derives the production fast path from the instructions and register roles. [Previous profile and C block](../prime-counted-loops/post-hoist-profile/README.md) · [Bytecode contract](../../../docs/bytecode.md#searches-with-an-early-exit)

| One scheduler, median elapsed ms | Previous executable | Updated, counted loops disabled | Updated, enabled | Matched C probe |
|---|---:|---:|---:|---:|
| Count primes from 2 through 250,000 | 167.498 | 157.675 | 59.413 | 63.182 |
| 10,000 bounded square-threshold searches | 98.500 | 96.755 | 12.586 | |
| Existing squared-residue accumulator, 7 million iterations | 6.907 | | 6.902 | |

The cleanest comparison toggles the optimization in the updated executable. Prime-count was 2.65× faster and won 16/16 pairs. The threshold search was 7.69× faster and won 18/18. Compared with the matched C probe the integrated prime loop won 14/16 pairs, with a median within-pair saving of 2.17 ms. That timing difference is small compared with the gain over ordinary dispatch. The unchanged accumulator won 6/12 pairs. All arms for a workload had identical total dispatches, reductions and collections on every run. [Raw trials](trials) · [Audited results](analysis.txt)

## AMD64 verification on zombie

Zombie clean-built the same working source with 6c and passed the full normal suite, including the early-exit state comparison at quanta 1–32. The subsequent benchmarks used one scheduler, normal inline GC, one discarded warmup pair per workload and alternating on/off order. The amd64 compiler produced the same two saved modules, byte for byte by SHA-1, as the limb measurements.

| Workload | Disabled median | Enabled median | Zombie speedup | Limb speedup | Faster pairs on zombie |
|---|---:|---:|---:|---:|---:|
| Prime-count through 250,000 | 360.84 ms | 150.57 ms | 2.40× | 2.65× | 16/16 |
| 10,000 bounded square-threshold searches | 217.13 ms | 24.02 ms | 9.04× | 7.69× | 18/18 |

Every run returned the expected answer (22,044 primes or a threshold-search total of 4,995,000). Dispatches, reductions and GC collections matched within every pair and matched limb. Absolute times refer to the individual hosts. To repeat, run `rc measure.rc /absolute/path/to/built/source` in an empty directory on amd64 and run `python3 audit.py` with the resulting trials on a host with Python. [Runner](zombie/measure.rc) · [Raw trials](zombie/trials) · [Audit](zombie/audit.py) · [Results](zombie/analysis.txt) · [Suite result](zombie/validation.txt)

## Second workload and correctness

The second search returns the first index whose square reaches a threshold, or −1 on exhaustion. Its exit is an ordered comparison. For a limit of 1,024, half of the searches hit at 1,000, and half exhaust the limit. The checked total is 4,995,000. Prime-count uses a remainder equality test to exit. On either loop the executor batches only complete continuing iterations. Ordinary instructions materialize the exit, including its scratch values and effects.

The C regression compares the optimized and general executors at **every yield** for quanta 1–32. It checks all registers in the frame, PC, stack and frame positions, reductions, pending branch charge, outstanding equality visits and the returned term or fault. Cases cover both exit paths, non-unit steps, boxed and float operands, signed inputs, the squaring boundary and a zero divisor. A valid near-match that overwrites the retained limit is rejected for acceleration. A source and saved-bytecode regression also requires a peer to respond during a million-step search. The full normal suite passed on limb. The saved fairness case passed with forced GC at one and four schedulers under both inline and offloaded collection. [Executor regression](../../../tests/process/exectest.c) · [Threshold search and fairness fixture](../../../tests/frontend/early-exit.nv) · [Validation output](validation.txt)

## Reproduction

Use separately built previous and integrated source trees on limb. Run `mk tests` in each. In a fresh scratch directory prepare the inputs for `prepare.py` from the earlier profile linked above: compile the previous tree's `examples/prime_pool.nv` using `-L lib -c` into `stock.nvb`, compile `bench/runs/prime-counted-loops/divisor-cost/replay.nv` into `replay.nvb`, and copy the previous `cmd/nervous/main.c` and `lib/exec.c` as `main.c` and `exec.c`. Run that Python script on a host copy of the inputs. Return `probe.c` and `block-exec.c` to scratch on limb. The baseline module hash is checked by the generator. Only run the fixture-specific control against that prime module.

Copy `stock.nvb` to `prime.nvb`. Compile `tests/frontend/early-exit.nv` to `square.nvb` and `bench/cpubound.nv` to `accumulate.nvb`. Check the [module hashes](modules.sha1). In scratch, run `rc build.rc /absolute/previous/tree /absolute/integrated/tree` and then `rc series.rc`. Each frontend times `nvmachinerun` with `nsec()` on limb, with file loading outside the measured interval. The builds use the native 7c toolchain. Matched arms run consecutively in balanced order with one scheduler and normal inline GC. Each invocation checks the answer. Block zero is a discarded warmup. The columns of `trials` are workload, block, arm, elapsed nanoseconds, dispatches, reductions and collections. Run `python3 audit.py` alongside the trials to reproduce the table and check the accounting.
