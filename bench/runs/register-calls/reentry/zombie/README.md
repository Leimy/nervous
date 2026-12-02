# Frame re-entry on amd64 zombie

Zombie clean-built the baseline and the opt-in prototype with 6c. The prototype passed the full regression suite in normal mode, with forced inline GC and with forced offloaded GC. The frame-state comparison passed at quanta 1–32, and the single-scheduler fairness fixture passed. [Validation](validation.txt)

| One scheduler, median ms | Baseline | Combined prototype | Zombie speedup | Limb speedup |
|---|---:|---:|---:|---:|
| Parity, 249,999 candidates | 49.103 | 29.722 | 1.65× | 1.95× |
| Prime-count through 250,000 | 125.931 | 81.170 | 1.55× | 1.67× |

In the primary 24 matched blocks, parity won 22/24 pairs and prime-count won 24/24. A second, two-build series alternated execution order. Parity fell from 49.026 to 29.067 ms (1.69×, 24/24 wins) and prime-count from 125.115 to 82.391 ms (1.52×, 23/24 wins). Medians include every measured block. Block zero was the warmup in each series. [Raw four-build series](trials) · [Two-build confirmation](confirm.trials) · [Audit output](analysis.txt)

The diagnostic builds reproduced the interaction seen on limb. Frame re-entry by itself took 138.790 ms for prime-count, slower than the 125.931 ms baseline. It reduced the number of divisor iterations run in batches from 9,347,511 to 6,670,251. The combined prototype restored all 9,347,511 while reducing general-interpreter instructions from 3,631,192 to 769,211. The batching change alone took 125.903 ms. Instruction coverage matched limb for every workload and build. [Untimed coverage](coverage)

The primary and confirmation series checked every answer and required zero benchmark collections. Prime-count returned 22,044 with 73,238 scheduler dispatches and 73,238,495 reductions. Parity returned 124,999 with 3,500 dispatches and 3,499,996 reductions. Both saved modules matched limb byte for byte by SHA-1. [Module hashes](modules.sha1)

## Reproduce

On zombie, run the parent report’s `build.rc` with a new absolute scratch directory for the default build. Run it again with a different directory and the second argument `baseline` for the old executor. Run `rc tests/run.rc` in the default tree for each GC mode. In an empty scratch directory, run `rc /path/to/run.rc /absolute/old/src /absolute/current/src`. The wrapper uses the parent timing and coverage runners with the amd64 toolchain, checks both compilers’ prime-count output, and reconstructs the hashed parity fixture. Each timed run brackets `nvmachinerun` with `nsec()` on zombie with one scheduler, counted loops enabled and normal inline GC. The host comparison uses each machine’s own baseline. From a copy of the results run `python3 audit.py /path/to/limb/reentry/report`. [AMD64 runner](run.rc) · [Audit script](audit.py) · [Limb comparison](../README.md)
